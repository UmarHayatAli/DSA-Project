"""
download_glove.py
-----------------
Gets the GloVe word vectors for SEMANTIC SEARCH and keeps only the words of
our lexicon.

GloVe (Stanford NLP) gives every English word a list of 100 numbers (a
"vector"). Words used in the same way have vectors that point in almost the
same direction, e.g. "automobile", "car" and "vehicle". The C++ search
engine compares these vectors with our own cosine similarity (semantic.h).

What the script does:
    STEP 1  Download glove.6B.100d.txt out of glove.6B.zip, published by
            Stanford NLP, into data/glove/ (only once). The zip (822 MB) holds
            four files (50d, 100d, 200d, 300d); we need only the 100d one,
            which is 134 MB packed. So the script reads the zip's table of
            contents (its last 64 KB) and downloads ONLY the bytes of the 100d
            file with HTTP range requests (6 times less), in 4 parts at the
            same time (faster). An interrupted download continues where it
            stopped. (If data/glove/glove.6B.zip is already there, it is used.)
            Sources, in this order:
              1. Stanford NLP's own copy on Hugging Face (huggingface.co/
                 stanfordnlp/glove): fast. Its 100d file is 861 bytes longer
                 than the one on the Stanford page; all lines we compared are
                 identical.
              2. The Stanford GloVe page (nlp.stanford.edu/projects/glove):
                 the original, but often very slow (20-50 KB/s).
    STEP 2  Read the lexicon of the index folder (lexicon.txt: wordID -> word).
    STEP 3  Unpack glove.6B.100d.txt (400,000 words, 100 numbers each; the
            checksum stored in the zip is checked) and keep the vectors of the
            words in our lexicon.
    STEP 4  Write <index folder>/vectors.bin and print a summary.

vectors.bin layout (all numbers little-endian):
    [magic u32 = 0x53434556 "VECS"] [number of lexicon words u32]
    [dimension u32 = 100] [number of vectors u32]
    then for every word that has a vector, in increasing wordID order:
        [wordID u32] [100 x f32]
The number of lexicon words lets the C++ side refuse a vectors.bin that was
made for another index (run the script again after building a new index).

Usage (run from the project folder, after build_index):
    python scripts/download_glove.py                    # index/
    python scripts/download_glove.py index_sample       # the 200-case sample
    python scripts/download_glove.py index index_sample # both (one download)

Only the Python standard library is used.
"""

import glob
import io
import os
import re
import struct
import sys
import threading
import time
import urllib.error
import urllib.request
import zipfile
import zlib

# ---------------------------------------------------------------
# Settings
# ---------------------------------------------------------------

URLS = [
    "https://huggingface.co/stanfordnlp/glove/resolve/main/glove.6B.zip",
    "https://downloads.cs.stanford.edu/nlp/data/glove.6B.zip",
    "https://nlp.stanford.edu/data/glove.6B.zip",   # old address, redirects to the one above
]
ZIP_MEMBER = "glove.6B.100d.txt"
DIMENSION = 100
MAGIC = 0x53434556            # the letters "VECS"

HEADERS = {"User-Agent": "Mozilla/5.0"}
TIMEOUT_SECONDS = 60
MAX_ATTEMPTS = 3
RETRY_WAIT_SECONDS = 5
CHUNK_BYTES = 1024 * 1024     # download 1 MB at a time
PARTS = 4                     # download in 4 parts at the same time

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GLOVE_DIR = os.path.join(PROJECT_DIR, "data", "glove")
ZIP_FILE = os.path.join(GLOVE_DIR, "glove.6B.zip")      # the whole zip, if someone has it
ENTRY_FILE = os.path.join(GLOVE_DIR, "glove.6B.100d.zipentry")   # only the 100d file, packed


# ---------------------------------------------------------------
# STEP 1: download only the 100d file out of the zip
# ---------------------------------------------------------------
#
# A zip file ends with a table of contents (the "central directory"): for
# every file inside, its name, packed size, real size, CRC-32 checksum and
# where its "local header" starts. The packed bytes follow that local header.

def zip_is_complete(path):
    """True if `path` is a readable zip that contains the 100d file."""
    if not os.path.exists(path) or not zipfile.is_zipfile(path):
        return False
    with zipfile.ZipFile(path) as z:
        return ZIP_MEMBER in z.namelist()


def fetch_range(url, first, last=None):
    """Bytes first..last (inclusive) of `url`; first < 0 means the last -first bytes."""
    headers = dict(HEADERS)
    if first < 0:
        headers["Range"] = "bytes=%d" % first
    else:
        headers["Range"] = "bytes=%d-%s" % (first, "" if last is None else last)
    response = urllib.request.urlopen(urllib.request.Request(url, headers=headers),
                                      timeout=TIMEOUT_SECONDS)
    if response.status != 206:
        response.close()
        raise IOError("the server does not send parts of files (HTTP %d)" % response.status)
    return response


def find_member(url):
    """Read the zip's table of contents; return (start, end, crc) of the 100d file's entry."""
    with fetch_range(url, -65536) as response:
        tail = response.read()
        # "Content-Range: bytes first-last/total"
        match = re.match(r"bytes (\d+)-(\d+)/(\d+)", response.headers.get("Content-Range", ""))
    if not match:
        raise ValueError("the server did not say which part it sent")
    first = int(match.group(1))
    eocd = tail.rfind(b"PK\x05\x06")                  # "end of central directory" record
    if eocd < 0:
        raise ValueError("no zip table of contents found")
    count, _size, cd_offset = struct.unpack("<HII", tail[eocd + 10:eocd + 20])
    p = cd_offset - first
    starts, wanted = [], None
    for _ in range(count):
        if tail[p:p + 4] != b"PK\x01\x02":
            raise ValueError("broken zip table of contents")
        crc, = struct.unpack("<I", tail[p + 16:p + 20])
        name_len, extra_len, comment_len = struct.unpack("<HHH", tail[p + 28:p + 34])
        local_header = struct.unpack("<I", tail[p + 42:p + 46])[0]
        name = tail[p + 46:p + 46 + name_len].decode()
        starts.append(local_header)
        if name == ZIP_MEMBER:
            wanted = (local_header, crc)
        p += 46 + name_len + extra_len + comment_len
    if wanted is None:
        raise ValueError("%s is not in the zip" % ZIP_MEMBER)
    # The entry ends where the next file starts (or where the table of contents starts).
    later = [x for x in starts if x > wanted[0]] + [cd_offset]
    return wanted[0], min(later), wanted[1]


def download_part(url, first, last, path, errors):
    """Download bytes first..last-1 of `url` into `path`, continuing what is already there."""
    try:
        have = os.path.getsize(path) if os.path.exists(path) else 0
        if have > last - first:
            os.remove(path)
            have = 0
        if have == last - first:
            return
        with fetch_range(url, first + have, last - 1) as response, open(path, "ab") as out:
            while True:
                chunk = response.read(CHUNK_BYTES // 4)
                if not chunk:
                    break
                out.write(chunk)
    except Exception as error:                          # reported by the main thread
        errors.append(error)


def download_entry(url):
    start, end, crc = find_member(url)
    size = end - start
    # The part files carry the checksum of the 100d file in their name, so parts
    # of different sources (different zips) are never mixed.
    prefix = os.path.join(GLOVE_DIR, "glove.6B.100d.%08x.part" % crc)
    bounds = [(start + size * i // PARTS, start + size * (i + 1) // PARTS) for i in range(PARTS)]
    paths = ["%s%d" % (prefix, i) for i in range(PARTS)]

    def have():
        return sum(os.path.getsize(x) for x in paths if os.path.exists(x))

    before = have()
    if before > 0:
        print("  continuing at %.0f of %.0f MB" % (before / 1e6, size / 1e6))
    else:
        print("  %s is %.0f MB packed (the whole zip: 822 MB), %d parts at once"
              % (ZIP_MEMBER, size / 1e6, PARTS))
    errors = []
    threads = [threading.Thread(target=download_part, args=(url, a, b, x, errors), daemon=True)
               for (a, b), x in zip(bounds, paths)]
    for t in threads:
        t.start()
    t0, next_report = time.time(), 0
    while any(t.is_alive() for t in threads):
        time.sleep(1)
        done = have()
        if done * 100 // size >= next_report:
            speed = (done - before) / 1e6 / max(time.time() - t0, 0.001)
            left = (size - done) / 1e6 / max(speed, 0.001) / 60
            print("  %3d%%  %4.0f / %.0f MB  (%.2f MB/s, about %.0f min left)"
                  % (done * 100 // size, done / 1e6, size / 1e6, speed, left), flush=True)
            next_report = done * 100 // size + 10
    if errors:
        raise errors[0]
    for (a, b), x in zip(bounds, paths):
        if os.path.getsize(x) != b - a:
            raise IOError("a part stopped early (%d of %d bytes)" % (os.path.getsize(x), b - a))
    with open(ENTRY_FILE + ".tmp", "wb") as out:            # join the parts in order
        for x in paths:
            with open(x, "rb") as part:
                while True:
                    block = part.read(CHUNK_BYTES * 8)
                    if not block:
                        break
                    out.write(block)
    os.replace(ENTRY_FILE + ".tmp", ENTRY_FILE)
    for x in glob.glob(os.path.join(GLOVE_DIR, "glove.6B.100d.*.part*")):
        os.remove(x)


def download_glove():
    if zip_is_complete(ZIP_FILE):
        print("STEP 1  using %s" % os.path.relpath(ZIP_FILE, PROJECT_DIR))
        return True
    if os.path.exists(ENTRY_FILE):
        print("STEP 1  %s already downloaded" % os.path.relpath(ENTRY_FILE, PROJECT_DIR))
        return True
    os.makedirs(GLOVE_DIR, exist_ok=True)
    print("STEP 1  downloading %s out of glove.6B.zip ..." % ZIP_MEMBER)
    for url in URLS:
        for attempt in range(1, MAX_ATTEMPTS + 1):
            try:
                print("  %s (attempt %d)" % (url, attempt))
                download_entry(url)
                print("  done")
                return True
            except (urllib.error.URLError, OSError, ValueError, KeyError) as error:
                print("  attempt %d: %s" % (attempt, error))
            time.sleep(RETRY_WAIT_SECONDS)
    print("ERROR: could not download the GloVe vectors. Check the internet connection and run")
    print("       again (the part already downloaded is kept and continued).")
    return False


def entry_lines():
    """The lines of glove.6B.100d.txt, unpacked from ENTRY_FILE (the CRC-32 is checked)."""
    with open(ENTRY_FILE, "rb") as f:
        header = f.read(30)                              # the zip "local header"
        if header[:4] != b"PK\x03\x04":
            raise ValueError("%s is broken: delete it and run again" % ENTRY_FILE)
        method, = struct.unpack("<H", header[8:10])
        crc_expected, packed, real = struct.unpack("<III", header[14:26])
        name_len, extra_len = struct.unpack("<HH", header[26:30])
        f.read(name_len + extra_len)
        if method != 8:
            raise ValueError("unexpected packing method %d" % method)
        unpack = zlib.decompressobj(-15)                 # raw "deflate", as in every zip
        crc, real_seen, rest = 0, 0, b""
        left = packed
        while left > 0:
            chunk = f.read(min(CHUNK_BYTES, left))
            if not chunk:
                break
            left -= len(chunk)
            data = unpack.decompress(chunk)
            crc = zlib.crc32(data, crc)
            real_seen += len(data)
            lines = (rest + data).split(b"\n")
            rest = lines.pop()
            for line in lines:
                yield line.decode("utf-8")
        if rest:
            yield rest.decode("utf-8")
        if left != 0 or crc != crc_expected or real_seen != real:
            raise ValueError("%s is broken (checksum): delete it and run again" % ENTRY_FILE)


def glove_lines():
    if zip_is_complete(ZIP_FILE):
        with zipfile.ZipFile(ZIP_FILE) as z, z.open(ZIP_MEMBER) as raw:
            for line in io.TextIOWrapper(raw, encoding="utf-8"):
                yield line
    else:
        yield from entry_lines()


# ---------------------------------------------------------------
# STEP 2: lexicon
# ---------------------------------------------------------------

def read_lexicon(index_dir):
    """Return (word -> wordID, number of words, word -> cf) from <index_dir>/lexicon.txt."""
    path = os.path.join(index_dir, "lexicon.txt")
    ids, cf = {}, {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("#"):
                continue
            word_id, word, _df, count = line.rstrip("\n").split("\t")
            ids[word] = int(word_id)
            cf[word] = int(count)
    return ids, len(ids), cf


# ---------------------------------------------------------------
# STEP 3 + 4: keep the vectors of our words, write vectors.bin
# ---------------------------------------------------------------

def read_glove(lexicons):
    """Read the 100d file once; return {index_dir: {wordID: packed 100 floats}}."""
    kept = {d: {} for d in lexicons}
    lines = 0
    for line in glove_lines():
        lines += 1
        parts = line.rstrip("\n").split(" ")
        if len(parts) != DIMENSION + 1:
            continue
        word = parts[0]
        packed = None
        for d, (ids, _n, _cf) in lexicons.items():
            word_id = ids.get(word)
            if word_id is not None:
                if packed is None:
                    packed = struct.pack("<%df" % DIMENSION, *map(float, parts[1:]))
                kept[d][word_id] = packed
        if lines % 100000 == 0:
            print("  %d GloVe words read" % lines, flush=True)
    return kept, lines


def write_vectors(index_dir, word_count, vectors):
    path = os.path.join(index_dir, "vectors.bin")
    with open(path, "wb") as out:
        out.write(struct.pack("<4I", MAGIC, word_count, DIMENSION, len(vectors)))
        for word_id in sorted(vectors):
            out.write(struct.pack("<I", word_id))
            out.write(vectors[word_id])
    return path


def main():
    index_dirs = sys.argv[1:] or ["index"]
    lexicons = {}
    for d in index_dirs:
        full = os.path.join(PROJECT_DIR, d) if not os.path.isabs(d) else d
        if not os.path.exists(os.path.join(full, "lexicon.txt")):
            print("ERROR: %s/lexicon.txt not found. Build the index first (build_index)." % d)
            return 1
        lexicons[full] = None

    if not download_glove():
        return 1

    print("STEP 2  reading the lexicon")
    for full in lexicons:
        lexicons[full] = read_lexicon(full)
        print("  %s: %d words" % (os.path.relpath(full, PROJECT_DIR), lexicons[full][1]))

    print("STEP 3  unpacking %s" % ZIP_MEMBER)
    start = time.time()
    kept, lines = read_glove(lexicons)
    print("  %d GloVe words read in %.0f s" % (lines, time.time() - start))

    print("STEP 4  writing vectors.bin")
    print()
    print("SUMMARY")
    for full, (ids, word_count, cf) in lexicons.items():
        vectors = kept[full]
        path = write_vectors(full, word_count, vectors)
        total_cf = sum(cf.values()) or 1
        covered_cf = sum(cf[w] for w, i in ids.items() if i in vectors)
        print("  %s" % os.path.relpath(path, PROJECT_DIR))
        print("    lexicon words with a vector : %d of %d (%.1f%%)"
              % (len(vectors), word_count, 100.0 * len(vectors) / max(word_count, 1)))
        print("    word occurrences covered    : %.1f%% (the words without a vector are rare)"
              % (100.0 * covered_cf / total_cf))
        print("    file size                   : %.1f MB" % (os.path.getsize(path) / 1e6))
    print("RESULT: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
