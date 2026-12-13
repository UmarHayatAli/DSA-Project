"""
pack_index.py
-------------
Makes the INDEX PACKAGE for deployment: one .tar.gz with everything the web
server needs at run time, so the Docker build (Render) only downloads and
unpacks it instead of downloading the dataset and building the index.

What the script does:
    STEP 1  Choose the cases: the full dataset (data/cases.jsonl, 54,359
            cases), the first N cases (--cases N), or the 200-case sample
            (--sample).
    STEP 2  Build the index with build/build_index (the current code, so the
            package always matches the server), into deploy/work/index.
            build_index checks its own output: 5 lines "CHECK OK" are required.
    STEP 3  Add the GloVe word vectors (scripts/download_glove.py; the GloVe
            file is downloaded only the first time).
    STEP 4  Pack ONLY the files the server reads into deploy/<name>.tar.gz:
                index/lexicon.bin  index/docindex.bin  index/barrels.bin
                index/barrel_NNN.bin  index/vectors.bin  index/PACKAGE.txt
                data/cases.jsonl   (the text of the cases, for snippets)
            forward.bin, inverted.bin and the .txt files are only needed to
            BUILD the index (about 1.3 GB for the full dataset), so they are
            left out. The paths are those the server uses by default, so after
            unpacking in the project folder "build/server index" just works.
            A <name>.tar.gz.sha256 file holds the checksum of the package.
    STEP 5  Check the package the way the deployment will use it: compare the
            checksum, unpack it into an EMPTY folder (deploy/check), start
            build/server there (index + data/cases.jsonl from the package
            only), send real requests (health, suggest, search, semantic
            search, a case, the web page) and measure the server's memory:
            the peak RAM (Windows: peak working set, Linux: VmHWM) must stay
            far below the 512 MB of Render's free plan.
    STEP 6  (only with --upload TAG) Upload the package to the GitHub Release
            TAG of this repository (made if it does not exist), in PARTS of
            50 MB: <name>.tar.gz.000, .001, ... and <name>.tar.gz.sha256 (the
            checksum of the whole package). GitHub cannot continue a broken
            upload, and 568 MB take about 30 minutes on a slow line, so: a
            part that GitHub already has (same size and SHA-256) is skipped,
            and running the script again after an interruption only uploads
            the missing parts. The Docker build joins them again with
                curl -fL "https://github.com/<owner>/<repo>/releases/download/
                          TAG/<name>.tar.gz.[000-0NN]" > <name>.tar.gz
            (the script prints the exact command) and compares the checksum.
            Needs a GitHub token with write access to the repository, in the
            GITHUB_TOKEN environment variable (or a logged-in "gh" program).

Usage (run from the project folder, after compiling with CMake):
    python scripts/pack_index.py               full dataset  -> deploy/caselaw-index-full.tar.gz
    python scripts/pack_index.py --cases 10000 first 10,000   -> deploy/caselaw-index-10000.tar.gz
    python scripts/pack_index.py --sample      200 cases      -> deploy/caselaw-index-sample.tar.gz
    python scripts/pack_index.py --check FILE  only STEP 5, for a package made before
                                               (e.g. one downloaded from the release)
    add --upload TAG to any of these to upload the package, e.g.
    python scripts/pack_index.py --check deploy/caselaw-index-full.tar.gz --upload index-v1

Only the Python standard library is used.
"""

import argparse
import ctypes
import datetime
import hashlib
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tarfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEPLOY_DIR = os.path.join(PROJECT_DIR, "deploy")
WORK_DIR = os.path.join(DEPLOY_DIR, "work")
CHECK_DIR = os.path.join(DEPLOY_DIR, "check")
WEB_DIR = os.path.join(PROJECT_DIR, "web")
RENDER_FREE_RAM_MB = 512
FULL_CASES = os.path.join(PROJECT_DIR, "data", "cases.jsonl")
SAMPLE_CASES = os.path.join(PROJECT_DIR, "sample", "sample.jsonl")
EXE = ".exe" if os.name == "nt" else ""

# The index files the server reads (SearchEngine::open); barrel_NNN.bin are added below.
SERVER_FILES = ["lexicon.bin", "docindex.bin", "barrels.bin", "vectors.bin"]


def program(name):
    path = os.path.join(PROJECT_DIR, "build", name + EXE)
    if not os.path.exists(path):
        sys.exit("ERROR: %s not found. Compile first: cmake --build build" % path)
    return path


def mb(size):
    return "%.1f MB" % (size / 1e6)


def sha256_of(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            block = f.read(8 * 1024 * 1024)
            if not block:
                return digest.hexdigest()
            digest.update(block)


# ---------------------------------------------------------------
# STEP 1: the cases
# ---------------------------------------------------------------

def choose_cases(args):
    if args.sample:
        return SAMPLE_CASES, "sample"
    if not os.path.exists(FULL_CASES):
        sys.exit("ERROR: data/cases.jsonl not found. Run: python scripts/download_dataset.py")
    if not args.cases:
        return FULL_CASES, "full"
    # The first N cases, as their own file: the document index stores where each
    # case is in THIS file, so the package must ship the same file.
    subset = os.path.join(WORK_DIR, "cases.jsonl")
    written = 0
    with open(FULL_CASES, "rb") as src, open(subset, "wb") as out:
        for line in src:
            if written == args.cases:
                break
            out.write(line)
            written += 1
    if written < args.cases:
        print("  note: the dataset has only %d cases" % written)
    return subset, str(args.cases)


# ---------------------------------------------------------------
# STEP 2 + 3: build the index, add the vectors
# ---------------------------------------------------------------

def build_index(cases_path, index_dir):
    start = time.time()
    result = subprocess.run([program("build_index"), cases_path, index_dir],
                            capture_output=True, text=True)
    checks = [l for l in result.stdout.splitlines() if l.strip().startswith("CHECK OK")]
    for line in result.stdout.splitlines():
        if line.strip().startswith(("cases indexed", "distinct words", "barrels")):
            print("  " + line.strip())
    if result.returncode != 0 or len(checks) < 5:
        print(result.stdout[-3000:])
        print(result.stderr[-3000:])
        sys.exit("ERROR: build_index failed (%d CHECK OK lines, exit code %d)"
                 % (len(checks), result.returncode))
    print("  %d x CHECK OK, %.0f s" % (len(checks), time.time() - start))


def add_vectors(index_dir):
    script = os.path.join(PROJECT_DIR, "scripts", "download_glove.py")
    result = subprocess.run([sys.executable, script, index_dir], capture_output=True, text=True)
    for line in result.stdout.splitlines():
        if "with a vector" in line or "occurrences covered" in line:
            print("  " + line.strip())
    if result.returncode != 0 or "RESULT: OK" not in result.stdout:
        print(result.stdout[-3000:])
        print(result.stderr[-3000:])
        sys.exit("ERROR: download_glove.py failed")


# ---------------------------------------------------------------
# STEP 4: pack
# ---------------------------------------------------------------

def git_commit():
    try:
        return subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=PROJECT_DIR,
                              capture_output=True, text=True).stdout.strip() or "unknown"
    except OSError:
        return "unknown"


def package_members(index_dir, cases_path):
    """(path on disk, path in the package) of every file the server needs."""
    barrels = sorted(f for f in os.listdir(index_dir)
                     if f.startswith("barrel_") and f.endswith(".bin"))
    # PACKAGE.txt first: it can be read without unpacking the rest.
    members = [(os.path.join(index_dir, "PACKAGE.txt"), "index/PACKAGE.txt")]
    members += [(os.path.join(index_dir, f), "index/" + f) for f in SERVER_FILES + barrels]
    members.append((cases_path, "data/cases.jsonl"))
    return members


def write_package_note(index_dir, label, cases_path):
    lines = sum(1 for _ in open(cases_path, "rb"))
    with open(os.path.join(index_dir, "PACKAGE.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("Caselaw Search Engine: index package (made by scripts/pack_index.py)\n")
        f.write("cases       : %d (%s)\n" % (lines, label))
        f.write("made        : %s\n" % datetime.datetime.now().strftime("%Y-%m-%d %H:%M"))
        f.write("code commit : %s\n" % git_commit())
        f.write("start       : build/server index   (reads data/cases.jsonl, port from PORT)\n")


def pack(members, package_path):
    start = time.time()
    tmp = package_path + ".tmp"
    with tarfile.open(tmp, "w:gz", compresslevel=6) as tar:
        for disk_path, name in members:
            tar.add(disk_path, arcname=name)
    os.replace(tmp, package_path)
    digest = sha256_of(package_path)
    with open(package_path + ".sha256", "w", encoding="ascii", newline="\n") as f:
        f.write("%s  %s\n" % (digest, os.path.basename(package_path)))
    return digest, time.time() - start


# ---------------------------------------------------------------
# STEP 5: check the package with the real server
# ---------------------------------------------------------------

def peak_memory(pid):
    """(peak RAM, RAM now) of a running process, in bytes; None if not available."""
    if os.name == "nt":
        from ctypes import wintypes

        class Counters(ctypes.Structure):
            _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD),
                        ("PeakWorkingSetSize", ctypes.c_size_t), ("WorkingSetSize", ctypes.c_size_t),
                        ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                        ("PagefileUsage", ctypes.c_size_t), ("PeakPagefileUsage", ctypes.c_size_t)]

        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        psapi = ctypes.WinDLL("psapi", use_last_error=True)
        kernel32.OpenProcess.restype = wintypes.HANDLE
        kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        psapi.GetProcessMemoryInfo.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD]
        handle = kernel32.OpenProcess(0x1000 | 0x0010, False, pid)   # query + read
        if not handle:
            return None
        counters = Counters()
        counters.cb = ctypes.sizeof(Counters)
        ok = psapi.GetProcessMemoryInfo(handle, ctypes.byref(counters), counters.cb)
        kernel32.CloseHandle(handle)
        return (counters.PeakWorkingSetSize, counters.WorkingSetSize) if ok else None
    try:
        values = {}
        with open("/proc/%d/status" % pid) as f:
            for line in f:
                key, _, rest = line.partition(":")
                if key in ("VmHWM", "VmRSS"):
                    values[key] = int(rest.split()[0]) * 1024
        return values["VmHWM"], values["VmRSS"]
    except (OSError, KeyError, ValueError):
        return None


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def get(port, path):
    """(status, JSON or text, milliseconds) of GET http://127.0.0.1:port/path."""
    start = time.time()
    try:
        with urllib.request.urlopen("http://127.0.0.1:%d%s" % (port, path), timeout=60) as r:
            status, body = r.status, r.read()
    except urllib.error.HTTPError as error:
        status, body = error.code, error.read()
    ms = (time.time() - start) * 1000
    try:
        return status, json.loads(body), ms
    except ValueError:
        return status, body.decode("utf-8", "replace"), ms


def check_package(package_path):
    start = time.time()
    # 1. Checksum.
    with open(package_path + ".sha256", encoding="ascii") as f:
        expected = f.read().split()[0]
    if sha256_of(package_path) != expected:
        sys.exit("ERROR: the checksum of %s is wrong" % package_path)
    print("  checksum OK")

    # 2. Unpack into an empty folder (only "data" members: no links, no paths outside).
    shutil.rmtree(CHECK_DIR, ignore_errors=True)
    os.makedirs(CHECK_DIR)
    with tarfile.open(package_path, "r:gz") as tar:
        names = tar.getnames()
        if hasattr(tarfile, "data_filter"):
            tar.extractall(CHECK_DIR, filter="data")
        else:
            tar.extractall(CHECK_DIR)
    print("  unpacked %d files into %s (%.0f s)"
          % (len(names), os.path.relpath(CHECK_DIR, PROJECT_DIR), time.time() - start))
    with open(os.path.join(CHECK_DIR, "index", "PACKAGE.txt"), encoding="utf-8") as f:
        cases_expected = int(f.read().split("cases       :")[1].split()[0])

    # 3. Start the server there, as the Docker image will: build/server index <port>.
    port = free_port()
    server = subprocess.Popen([program("server"), "index", str(port), "data/cases.jsonl", WEB_DIR],
                              cwd=CHECK_DIR, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, bufsize=1)
    output, ready = [], threading.Event()

    def read_output():
        for line in server.stdout:
            output.append(line.rstrip())
            if "listening on" in line:
                ready.set()
    threading.Thread(target=read_output, daemon=True).start()
    try:
        if not ready.wait(300) or server.poll() is not None:
            print("\n".join(output[-20:]))
            sys.exit("ERROR: the server did not start from the package")
        for line in output:
            if line.startswith("loaded"):
                print("  server: " + line)
        after_load = peak_memory(server.pid)

        # 4. Real requests.
        q = urllib.parse.quote
        requests = [
            ("health", "/api/health", lambda j: j.get("status") == "ok" and j.get("cases") == cases_expected,
             lambda j: "%d cases, %d words" % (j["cases"], j["words"])),
            ("stats", "/api/stats", lambda j: j.get("semantic") is True,
             lambda j: "years %s-%s, semantic %s" % (j["firstYear"], j["lastYear"], j["semantic"])),
            ("suggest", "/api/suggest?q=negl", lambda j: len(j.get("suggestions", [])) > 0,
             lambda j: ", ".join(s["word"] for s in j["suggestions"][:3]) + ", ..."),
            ("search", "/api/search?q=negligence", lambda j: j.get("total", 0) > 0,
             lambda j: "%d cases, server %.1f ms" % (j["total"], j["ms"])),
            ("semantic", "/api/search?q=%s&semantic=1" % q("negligence"),
             lambda j: j.get("semantic") is True and len(j.get("added", [])) > 0,
             lambda j: "%d cases, added %s, server %.1f ms"
             % (j["total"], " ".join(a["word"] for a in j["added"]), j["ms"])),
            ("common words", "/api/search?q=%s" % q("the of to and in"), lambda j: j.get("total", 0) > 0,
             lambda j: "%d cases, server %.1f ms" % (j["total"], j["ms"])),
            ("case", "/api/case/0", lambda j: bool(j.get("title")) and bool(j.get("opinions")),
             lambda j: j["title"]),
            ("web page", "/", lambda t: isinstance(t, str) and "<html" in t.lower(),
             lambda t: "%d bytes of HTML" % len(t)),
        ]
        failed = 0
        print("  %-13s %-6s %9s  %s" % ("request", "status", "time", "answer"))
        for name, path, good, show in requests:
            status, body, ms = get(port, path)
            ok = status == 200 and good(body)
            failed += not ok
            print("  %-13s %-6s %7.0f ms  %s%s" % (name, status, ms, show(body) if ok else str(body)[:80],
                                                  "" if ok else "   <- FAILED"))
        memory = peak_memory(server.pid)
    finally:
        server.terminate()
        try:
            server.wait(10)
        except subprocess.TimeoutExpired:
            server.kill()

    shutil.rmtree(CHECK_DIR, ignore_errors=True)
    if memory:
        print("  server memory  : %s after loading, peak %s after the requests "
              "(Render free plan: %d MB)" % (mb(after_load[0]) if after_load else "?",
                                             mb(memory[0]), RENDER_FREE_RAM_MB))
    if failed:
        sys.exit("ERROR: %d request(s) failed" % failed)
    if memory and memory[0] > RENDER_FREE_RAM_MB * 1e6 * 0.8:
        sys.exit("ERROR: the server needs more than 80%% of %d MB" % RENDER_FREE_RAM_MB)
    print("  check OK (%.0f s)" % (time.time() - start))
    return memory


# ---------------------------------------------------------------
# STEP 6: upload to a GitHub Release
# ---------------------------------------------------------------

API = os.environ.get("GITHUB_API_URL", "https://api.github.com").rstrip("/")


def github_repo():
    url = subprocess.run(["git", "remote", "get-url", "origin"], cwd=PROJECT_DIR,
                         capture_output=True, text=True).stdout.strip()
    match = re.search(r"github\.com[:/]([^/]+)/([^/]+?)(\.git)?/?$", url)
    if not match:
        sys.exit("ERROR: the git remote 'origin' is not a GitHub repository: %s" % url)
    return match.group(1), match.group(2)


def github_token():
    for name in ("GITHUB_TOKEN", "GH_TOKEN"):
        if os.environ.get(name, "").strip():
            return os.environ[name].strip()
    if shutil.which("gh"):
        result = subprocess.run(["gh", "auth", "token"], capture_output=True, text=True)
        if result.returncode == 0 and result.stdout.strip():
            return result.stdout.strip()
    sys.exit("ERROR: no GitHub token. Make one on GitHub (Settings -> Developer settings ->\n"
             "       Fine-grained tokens, this repository, Contents: Read and write) and run\n"
             "       $env:GITHUB_TOKEN = \"<token>\"   (PowerShell) before this script.")


def api(method, url, token, data=None):
    headers = {"Authorization": "Bearer " + token, "Accept": "application/vnd.github+json",
               "X-GitHub-Api-Version": "2022-11-28", "User-Agent": "caselaw-pack-index"}
    body = None
    if data is not None:
        body = json.dumps(data).encode("utf-8")
        headers["Content-Type"] = "application/json"
    request = urllib.request.Request(url, data=body, method=method, headers=headers)
    try:
        with urllib.request.urlopen(request, timeout=60) as response:
            raw = response.read()
            return response.status, json.loads(raw) if raw else None
    except urllib.error.HTTPError as error:
        raw = error.read()
        try:
            return error.code, json.loads(raw)
        except ValueError:
            return error.code, raw.decode("utf-8", "replace")


PART_BYTES = 50 * 1000 * 1000      # upload in parts of 50 MB (about 2.5 min each at 0.33 MB/s)


class UploadProgress:
    """Bytes offset ... offset + length - 1 of a file, printing how much was read (sent)."""

    def __init__(self, path, offset, length):
        self.file = open(path, "rb")
        self.file.seek(offset)
        self.size = self.left = length
        self.done, self.next_report, self.start = 0, 0, time.time()

    def read(self, n=-1):
        n = 1 << 20 if n is None or n < 0 else n
        block = self.file.read(min(n, self.left))
        self.left -= len(block)
        self.done += len(block)
        if self.size >= 1e6 and self.done * 100 // self.size >= self.next_report and self.done:
            speed = self.done / 1e6 / max(time.time() - self.start, 0.001)
            print("      %3d%%  %s of %s  (%.2f MB/s)" % (self.done * 100 // self.size, mb(self.done),
                                                       mb(self.size), speed), flush=True)
            self.next_report = self.done * 100 // self.size + 25
        return block

    def close(self):
        self.file.close()


def slice_sha256(path, offset, length):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        f.seek(offset)
        while length > 0:
            block = f.read(min(8 * 1024 * 1024, length))
            if not block:
                break
            digest.update(block)
            length -= len(block)
    return digest.hexdigest()


def release_assets(release_url, token):
    status, release = api("GET", release_url, token)
    if status != 200:
        sys.exit("ERROR: GitHub answered %d: %s" % (status, str(release)[:300]))
    return release, {a["name"]: a for a in release.get("assets", [])}


def asset_matches(asset, size, digest):
    """True if GitHub already has this part completely (digest is checked when GitHub gives it)."""
    if asset.get("state") not in (None, "uploaded") or asset.get("size") != size:
        return False
    given = asset.get("digest") or ""
    return not given or given == "sha256:" + digest


def upload_part(release, name, path, offset, length, token):
    url = release["upload_url"].split("{")[0] + "?name=" + urllib.parse.quote(name)
    content_type = "text/plain" if name.endswith(".sha256") else "application/octet-stream"
    for attempt in range(1, 4):
        body = UploadProgress(path, offset, length)
        request = urllib.request.Request(url, data=body, method="POST", headers={
            "Authorization": "Bearer " + token, "Accept": "application/vnd.github+json",
            "User-Agent": "caselaw-pack-index", "Content-Type": content_type,
            "Content-Length": str(length)})
        try:
            with urllib.request.urlopen(request, timeout=300) as response:
                return json.loads(response.read())
        except (urllib.error.URLError, OSError) as error:
            print("    attempt %d: %s" % (attempt, error))
            # A broken upload can leave a half asset behind: remove it before trying again.
            release, assets = release_assets(release["url"], token)
            if name in assets:
                api("DELETE", assets[name]["url"], token)
            time.sleep(5)
        finally:
            body.close()
    sys.exit("ERROR: could not upload %s; run the same command again to continue" % name)


def upload(package_path, tag):
    owner, repo = github_repo()
    token = github_token()
    base = "%s/repos/%s/%s" % (API, owner, repo)
    name = os.path.basename(package_path)
    size = os.path.getsize(package_path)
    with open(package_path + ".sha256", encoding="ascii") as f:
        digest_line = f.read().strip()

    # The parts: name.000, name.001, ... of at most PART_BYTES each.
    count = max(1, (size + PART_BYTES - 1) // PART_BYTES)
    parts = [("%s.%03d" % (name, i), i * PART_BYTES, min(PART_BYTES, size - i * PART_BYTES))
             for i in range(count)]
    download_base = "https://github.com/%s/%s/releases/download/%s" % (owner, repo, tag)
    join = 'curl -fL "%s/%s.[000-%03d]" > %s' % (download_base, name, count - 1, name)

    status, release = api("GET", "%s/releases/tags/%s" % (base, urllib.parse.quote(tag)), token)
    if status == 404:
        status, release = api("POST", base + "/releases", token,
                              {"tag_name": tag, "name": "Index package " + tag, "body": "uploading"})
    if status not in (200, 201):
        sys.exit("ERROR: GitHub answered %d: %s" % (status, str(release)[:300]))
    print("  release %s of %s/%s: %s in %d parts of at most %s"
          % (tag, owner, repo, mb(size), count, mb(PART_BYTES)))
    release, assets = release_assets(release["url"], token)

    # Files of an older package under this name that are not part of this one.
    wanted = {p[0] for p in parts} | {name + ".sha256"}
    for old_name, asset in assets.items():
        if old_name.startswith(name) and old_name not in wanted:
            print("  removing old %s" % old_name)
            api("DELETE", asset["url"], token)

    start = time.time()
    uploaded = 0
    for part_name, offset, length in parts:
        digest = slice_sha256(package_path, offset, length)
        asset = assets.get(part_name)
        if asset and asset_matches(asset, length, digest):
            print("  %s: already on GitHub, skipped" % part_name)
            continue
        if asset:                                       # half uploaded or different: replace it
            api("DELETE", asset["url"], token)
        print("  %s: uploading %s" % (part_name, mb(length)))
        result = upload_part(release, part_name, package_path, offset, length, token)
        if not asset_matches(result, length, digest):
            sys.exit("ERROR: GitHub has %s with another size or checksum; run again" % part_name)
        uploaded += length

    # The checksum of the whole package (small: always uploaded again).
    release, assets = release_assets(release["url"], token)
    if name + ".sha256" in assets:
        api("DELETE", assets[name + ".sha256"]["url"], token)
    upload_part(release, name + ".sha256", package_path + ".sha256", 0,
                os.path.getsize(package_path + ".sha256"), token)

    with tarfile.open(package_path, "r:gz") as tar:
        note = tar.extractfile("index/PACKAGE.txt").read().decode("utf-8")
    body = ("Index package for deployment, made by `scripts/pack_index.py`.\n\n```\n%s```\n\n"
            "The package `%s` (%s) is uploaded in %d parts. Join them and check the checksum "
            "(Linux, in the project folder):\n\n```\n%s\necho \"%s\" | sha256sum -c -\n"
            "tar -xzf %s\n```\n\nThis gives `index/` and `data/cases.jsonl`; start the server "
            "with `build/server index`." % (note, name, mb(size), count, join, digest_line, name))
    api("PATCH", release["url"], token, {"body": body})

    print("  uploaded %s in %.0f min; all %d parts are on GitHub"
          % (mb(uploaded), (time.time() - start) / 60, count))
    print("  download and join:")
    print("    " + join)
    print("    sha256: " + digest_line.split()[0])


def main():
    parser = argparse.ArgumentParser(description="Make the index package for deployment.")
    parser.add_argument("--cases", type=int, default=0, help="only the first N cases")
    parser.add_argument("--sample", action="store_true", help="the 200-case sample")
    parser.add_argument("--no-check", action="store_true", help="skip STEP 5")
    parser.add_argument("--check", metavar="FILE",
                        help="use a package made before: check it (and upload it with --upload)")
    parser.add_argument("--upload", metavar="TAG", help="upload to the GitHub Release TAG")
    parser.add_argument("--part-mb", type=int, default=50, help=argparse.SUPPRESS)  # for tests
    args = parser.parse_args()
    if args.cases < 0 or args.part_mb < 1:
        sys.exit("ERROR: --cases and --part-mb must be positive")
    global PART_BYTES
    PART_BYTES = args.part_mb * 1000 * 1000
    if args.upload:
        github_repo()
        github_token()          # stop now, not after building, if there is no token
    if args.check:
        if not args.no_check:           # --check FILE --no-check --upload TAG: only upload
            print("STEP 5  checking %s with the server" % args.check)
            check_package(os.path.abspath(args.check))
        if args.upload:
            print("STEP 6  uploading to GitHub")
            upload(os.path.abspath(args.check), args.upload)
        print("RESULT: OK")
        return

    shutil.rmtree(WORK_DIR, ignore_errors=True)
    os.makedirs(WORK_DIR)
    index_dir = os.path.join(WORK_DIR, "index")

    print("STEP 1  choosing the cases")
    cases_path, label = choose_cases(args)
    print("  %s (%s)" % (os.path.relpath(cases_path, PROJECT_DIR), label))

    print("STEP 2  building the index (build_index)")
    build_index(cases_path, index_dir)

    print("STEP 3  adding the word vectors (download_glove.py)")
    add_vectors(index_dir)

    print("STEP 4  packing the files the server needs")
    write_package_note(index_dir, label, cases_path)
    members = package_members(index_dir, cases_path)
    package_path = os.path.join(DEPLOY_DIR, "caselaw-index-%s.tar.gz" % label)
    digest, seconds = pack(members, package_path)
    unpacked = sum(os.path.getsize(p) for p, _ in members)
    left_out = sum(os.path.getsize(os.path.join(index_dir, f)) for f in os.listdir(index_dir)
                   if os.path.join(index_dir, f) not in {p for p, _ in members})

    print()
    print("SUMMARY")
    print("  package          : %s" % os.path.relpath(package_path, PROJECT_DIR))
    print("  packed size      : %s (packed in %.0f s)" % (mb(os.path.getsize(package_path)), seconds))
    print("  unpacked size    : %s in %d files" % (mb(unpacked), len(members)))
    print("    index files    : %s" % mb(unpacked - os.path.getsize(cases_path)))
    print("    cases.jsonl    : %s" % mb(os.path.getsize(cases_path)))
    print("  left out         : %s (forward/inverted index and .txt, only for building)"
          % mb(left_out))
    print("  sha256           : %s" % digest)

    if not args.no_check:
        print()
        print("STEP 5  checking the package with the server")
        check_package(package_path)
    if args.upload:
        print("STEP 6  uploading to GitHub")
        upload(package_path, args.upload)
    print("RESULT: OK")


if __name__ == "__main__":
    main()
