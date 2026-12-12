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

Usage (run from the project folder, after compiling with CMake):
    python scripts/pack_index.py               full dataset  -> deploy/caselaw-index-full.tar.gz
    python scripts/pack_index.py --cases 10000 first 10,000   -> deploy/caselaw-index-10000.tar.gz
    python scripts/pack_index.py --sample      200 cases      -> deploy/caselaw-index-sample.tar.gz

Only the Python standard library is used.
"""

import argparse
import datetime
import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import time

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEPLOY_DIR = os.path.join(PROJECT_DIR, "deploy")
WORK_DIR = os.path.join(DEPLOY_DIR, "work")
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
    members = [(os.path.join(index_dir, f), "index/" + f) for f in SERVER_FILES + barrels]
    members.append((os.path.join(index_dir, "PACKAGE.txt"), "index/PACKAGE.txt"))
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


def main():
    parser = argparse.ArgumentParser(description="Make the index package for deployment.")
    parser.add_argument("--cases", type=int, default=0, help="only the first N cases")
    parser.add_argument("--sample", action="store_true", help="the 200-case sample")
    args = parser.parse_args()
    if args.cases < 0:
        sys.exit("ERROR: --cases must be positive")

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
    print("RESULT: OK")


if __name__ == "__main__":
    main()
