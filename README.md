# Caselaw Search Engine

CS-250 Data Structures and Algorithms semester project (NUST SEECS, BESE-2025 A).

A search engine based on the paper *The Anatomy of a Large-Scale Hypertextual Web
Search Engine* (Brin and Page, 1998). It searches 54,359 Arkansas court cases from the
Caselaw Access Project. The core engine is written in C++17, and all index data is stored
in files (no database).

**Live site:** https://caselaw-search-production.up.railway.app

**Team:** M. Aizaz Wajid (548772), Umar Hayat Ali (561900), Tahreem Zafar (547588)

This README has three parts:

1. [What is done, what is left, next step](#part-1-what-is-done-what-is-left-next-step)
2. [How to reach the current level](#part-2-how-to-reach-the-current-level)
3. [The work done, explained](#part-3-the-work-done-explained)

---

# Part 1: What is done, what is left, next step

### Done ✅

| Part | What it does |
|---|---|
| Dataset download | Downloads all Arkansas cases and keeps the 54,359 with at least 100 opinion words |
| Document index | docID → title, citation, date, court, PageRank, where the case is in the file |
| Tokenizer | Cleans text into words (also used later for search queries) |
| Lexicon | word → wordID, plus how often each word appears |
| Forward index | case → its words and their positions |
| Inverted index | word → the cases that contain it, with positions |
| Barrels | The inverted index cut into 20 files of about 32 MB, each holding a range of wordIDs |
| Search + ranking | Finds the cases that contain every query word and ranks them (`build/search`) |
| Autocomplete | Trie of all 221,742 words: finishes the word being typed, most frequent first (`build/autocomplete`) |
| Web server + web UI | `build/server` loads the index once, serves the web page (`web/`) and answers `/api/search`, `/api/suggest`, `/api/case`, `/api/stats` as JSON: search, autocomplete, similar words, reading cases and adding cases in the browser |
| Semantic search | GloVe word vectors and our own cosine similarity: a query also finds similar words (`build/search --semantic`, `build/similar`) |
| Adding documents | New cases (`.jsonl`, `.json` or plain `.txt`) are added to a finished index without rebuilding it and can be searched at once (`build/add_cases`, or **Add a case** on the web page) |

**Part 1 (lexicon, forward index, inverted index), the barrels, search, autocomplete,
semantic search and the web UI are complete** and tested on the full dataset: 8 test programs pass and all 5
index checks print `CHECK OK`. **Adding documents** is complete and tested on the sample
(3 more test programs, 11 in all); see section 12.

Each part is explained in [Part 3](#part-3-the-work-done-explained).

### Last step ✅ Search, autocomplete and semantic search

| Part | Member | What was built | Files | Result |
|---|---|---|---|---|
| A: Search + ranking | Umar Hayat Ali | One-word and multi-word search, ranked results | `search.h`, `search.cpp`, `search_main.cpp`, `test_search.cpp` | ✅ Done (section 8) |
| B: Autocomplete | M. Aizaz Wajid | Trie of all lexicon words, most frequent first | `trie.h`, `trie.cpp`, `autocomplete_main.cpp`, `test_trie.cpp` | ✅ Done (section 9), 0.001 ms per suggestion |
| C: Semantic search | M. Aizaz Wajid | GloVe word vectors, our own cosine similarity, similar words added to a query | `scripts/download_glove.py`, `semantic.h`, `semantic.cpp`, `similar_main.cpp`, `test_semantic.cpp` | ✅ Done (section 11), "automobile" also finds "car", "vehicle" |

The web server and web UI (section 10) use all three: the search box shows autocomplete
suggestions while typing, results are ranked by `SearchEngine::search`, and `semantic=1` turns
on similar words. Server: Tahreem Zafar (`/api/health`, `/api/search` ranks and checks, `/api/suggest`
last-word rule and `k`) and Umar Hayat Ali (`/api/search` pages, snippets and semantic,
`/api/suggest`, `/api/case`, `/api/stats`, the web page).

### Left ⏳ (deadline: 16 Dec, viva 18 Dec)

Everything above is done and merged into `main`. **Only these parts are left:**

| # | Part | What is needed | Course requirement | Member |
|---|---|---|---|---|
| 1 | **Adding documents** | ✅ Done (section 12): `build/add_cases` and the server's `POST /api/add` add `.jsonl`, `.json` or plain-text cases through an added barrel (200 cases in 0.44 s on the sample); added cases are searched, suggested and shown like built ones. The web page has an **Add a case** form | Indexed in under 1 minute, search keeps working | Tahreem Zafar, web form: Umar Hayat Ali |
| 2 | **Deployment** | ✅ **The site is online (section 14): [live site](https://caselaw-search-production.up.railway.app)**, on Railway instead of Render, because Render asked for a bank card. **Left:** Tahreem's online checks, and asking the teacher if Railway is accepted. **Index package ✅ done (section 13):** the full index as one 568 MB package in the GitHub Release `index-v1` (12 parts of 50 MB, joined by one `curl` command); the server needs 207 MB RAM with it at most (Render free plan: 512 MB) | Docker on Render | M. Aizaz Wajid, Umar Hayat Ali, Tahreem Zafar (see [below](#who-does-what-deployment)) |
| 3 | **Similar-words switch in the web page** | ✅ Done (section 10): the **Include similar words** switch on the home and results pages; the added words are shown | Semantic search usable from the UI | Umar Hayat Ali |
| 4 | **Final check and viva** | Build everything from a fresh clone, run all tests and the full build, update this README, prepare the report and the demo | 2 GB RAM limit, 20+ commits from every member | everyone |

**Every part:** write your name in the table when you start, `git switch main`, `git pull`,
then work on your own branch. Add your files to `CMakeLists.txt` (if Git shows a conflict
there, keep both sides). Add unit tests; `ctest --test-dir build` must pass. Add a section to
Part 3 of this README (what it is, how it is done, commands, result), then merge into `main`.

Viva: **18 Dec**.

### Who does what (deployment)

| Member | Part | Why | Done when |
|---|---|---|---|
| **M. Aizaz Wajid** | **Index for deployment.** A script that builds the chosen index (full or a subset) together with `vectors.bin`, packs it, and uploads it somewhere the build can download it (e.g. a GitHub Release). Measures its size and the server's memory with it. | Wrote `download_dataset.py`, `download_glove.py` and semantic search | ✅ Done (section 13): `python scripts/pack_index.py` makes, checks and (with `--upload`) uploads the package; 568 MB packed, server at most 207 MB RAM; uploaded as release `index-v1` (12 parts, checksums checked) |
| **Umar Hayat Ali** | **Docker and Render.** A `Dockerfile` that compiles on Linux (g++, CMake, Ninja), downloads Aizaz's index package and starts `build/server` with Render's `PORT`. A `render.yaml`, and a health check on `/api/health`. | Built the server, the web page and the `PORT` support | ✅ Done (section 14): the `Dockerfile` is tested and the site runs on Railway (Render asked for a bank card) |
| **Tahreem Zafar** | **Checks and the final run.** Build from a fresh clone on Linux (in Docker) and run all 11 test programs there. Confirm the 2 GB limit is met and memory fits Railway (1 GB). `ADD_TOKEN` is already set on Railway (Variables tab); test `/api/add` online. Decide what happens to added cases on restart (persistent disk, or note it as a limit). Write the README "Deployment" section. | Built adding documents and `/api/add`, which deployment affects | Tests pass on Linux; README explains deploying and its limits |

---

# Part 2: How to reach the current level

Do these steps once, in order. Type the commands in the VS Code terminal (PowerShell)
unless a step says otherwise.

### Step 1: Install Git and Python

Check that both are installed:

```
git --version
python --version        (must be 3.10 or newer)
```

If not, install them from git-scm.com and python.org.

### Step 2: Install the C++ tools (g++, CMake, Ninja), about 20 minutes

1. Install MSYS2 (in PowerShell):
   ```
   winget install --id MSYS2.MSYS2 -e
   ```
2. Open the **MSYS2 UCRT64** terminal from the Start menu and run:
   ```
   pacman -Syu
   pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-gdb
   ```
   If `pacman -Syu` closes the window, open it again and run `pacman -Syu` once more.
3. Add `C:\msys64\ucrt64\bin` to your `Path` (Start → search "Edit the system environment
   variables" → Environment Variables → Path). If `C:\MinGW\bin` is listed, remove it or
   move the new folder above it (the old g++ 6.x does not support C++17 fully).
4. Restart VS Code and check in a new terminal:
   ```
   g++ --version      (should show 16.x)
   cmake --version    (should show 4.x)
   ```

| Tool | What it is for |
|---|---|
| g++ | C++17 compiler |
| CMake | Reads `CMakeLists.txt` (which `.cpp` files make which program) and runs the compiler |
| Ninja | Fast build runner used by CMake |

### Step 3: Get the code

First time:

```
git clone https://github.com/UmarHayatAli/DSA-Project.git
cd DSA-Project
```

Already cloned before:

```
git switch main
git pull
```

Open **the `DSA-Project` folder itself** in VS Code (File → Open Folder), so every terminal
starts in the right place. Then make your own branch with your name:

```
git switch -c TahreemZafar
```

### Step 4: Compile and run the tests

```
cmake -S . -B build -G Ninja      (only the first time)
cmake --build build               (again after every code change or git pull)
ctest --test-dir build
```

Expected: no errors, and `100% tests passed out of 11`.

### Step 5: Build the indexes on the 200-case sample (under 1 second)

The sample is already in the repository, so this works without downloading anything:

```
build/build_index sample/sample.jsonl index_sample
```

Expected: five lines starting with `CHECK OK`. The folder `index_sample/` now holds the
index files; open the `.txt` files in VS Code to look at them.

The sample is small (4 MB of lists), so it fits in one 32 MB barrel. To see it split into
several barrels, give a smaller barrel size in MB as a third argument:

```
build/build_index sample/sample.jsonl index_sample 1
```

Expected: `barrels : 5 (target 1 MB each)` and again five lines starting with `CHECK OK`.

Then search the sample:

```
build/search index_sample negligence
```

Expected: `13 cases contain every word`, then the 10 best cases (title, citation, date,
court, score). Run `build/search index_sample` without a query to type several queries
(an empty line quits).

Then try autocomplete on the sample:

```
build/autocomplete index_sample negl
```

Expected: `7 suggestions`, starting with `neglect  (in 28 cases)`. Run
`build/autocomplete index_sample` without text to type several (an empty line quits).

Then start the web server on the sample (it keeps running; `Ctrl+C` stops it):

```
build/server index_sample 8080 sample/sample.jsonl
```

Expected: `loaded 200 cases, 17516 words` and `listening on http://localhost:8080`. Open
**http://localhost:8080** in the browser: the search page. Type `negl` to see suggestions,
search `negligence` (13 cases) and click a result to read the case. In a second terminal:

```
curl.exe "http://localhost:8080/api/suggest?q=negl"
```

Expected: `{"ms":...,"prefix":"negl","suggestions":[{"df":28,"word":"neglect"},...]}`
(7 suggestions). Then search through the server:

```
curl.exe "http://localhost:8080/api/search?q=negligence"
```

Expected: `"totalMatches":13` and 10 results, the first one `"title":"Palmer v. Ashley"`.
You can also open these addresses in the browser.

Then add a case to the finished index (stop the server first, `Ctrl+C`). Save this as
`zebra.txt`:

```
Zebra Holdings v. Okapi Transport
Date: 2025-11-03
Court: Arkansas Court of Appeals
The zebra was carried by the okapi company in breach of contract. Affirmed.
```

```
build/add_cases index_sample zebra.txt
build/search index_sample zebra
```

Expected: `added 1 cases (docIDs 200 ... 200), 3 new words` and a time far under 1 minute;
then the search finds `Zebra Holdings v. Okapi Transport`. Building the sample index again
(`build/build_index sample/sample.jsonl index_sample`) removes added cases again.

**For writing and testing code, the sample is enough.** The full dataset is only needed for
final testing and for measuring speed and memory.

### Step 6: Download the full dataset (one-time, about 30-45 minutes)

```
python scripts/download_dataset.py
```

Expected at the end: `KEPT (in cases.jsonl) ... 54,359` and `RESULT: OK`.

While it runs, it prints one line per volume, e.g. `[ark 63/375] volume 63: downloaded, 120 cases`.
To check progress, run `python scripts/check_download.py` in a **second** terminal.

| What you see | Meaning | What to do |
|---|---|---|
| New `[ark N/375]` lines keep appearing | Running | Wait |
| `attempt 1: timed out` | Server is slow, the script retries by itself | Wait |
| No new line for minutes, `check_download.py` says `PROBABLY PAUSED/STOPPED` | Stopped (internet, sleep, terminal closed) | Run the download command again |
| `volume N: FAILED` | That volume failed after all retries | At the end, run the download command again |
| `SUMMARY` and `RESULT: OK` | Finished | Go to Step 7 |

Re-running is always safe: finished volumes are skipped. Do not let the laptop sleep while it runs.

### Step 7: Build the indexes on the full dataset (about 1-2 minutes)

```
build/build_index data/cases.jsonl index
```

Expected: `cases indexed : 54359`, `distinct words : 221742`, `hits stored : 104633367`
(printed for the forward and the inverted index), `barrels : 20 (target 32 MB each)`, and
five lines starting with `CHECK OK`. Then `build/search index negligence` must print
`6635 cases contain every word`, and `build/autocomplete index neg` must print
`negligence  (in 6635 cases)` first.

### Step 8: Download the word vectors for semantic search (one-time, about 3 minutes)

```
python scripts/download_glove.py index index_sample
```

It downloads only the 134 MB that hold `glove.6B.100d.txt` (not the whole 822 MB zip) into
`data/glove/`, then writes `vectors.bin` into both index folders. Expected at the end:
`lexicon words with a vector : 86804 of 221742`, `13306 of 17516` for the sample, and
`RESULT: OK`. Then:

```
build/similar index automobile
build/search index --semantic stolen automobile
```

Expected: `auto` (0.865) as the most similar word to `automobile`, and
`461 cases contain every word` (309 without `--semantic`).

If the download is interrupted, run the command again: it continues where it stopped. After
building an index again (Step 5 or 7), run the script again for that folder; it does not
download again.

**✅ You are now at the current level.** The next step is deployment and the server part of
adding documents (see Part 1). To try adding cases, see the end of Step 5.

### Everyday workflow

```
git pull                        get the latest code
cmake --build build             recompile
ctest --test-dir build          run the tests
git add <files>
git commit -m "What you changed"
git push                        (first time on a new branch: git push -u origin <branch>)
```

Git rules:

- Work on your own branch; merge into `main` when your part works and all tests pass.
- Commit often under your own name (the course needs 20+ commits, from every member).
- Write commit messages yourself and do **not** add `Co-Authored-By` lines: only the three
  team members should appear as contributors.
- Never commit `data/`, `index/`, `index_sample/` or `build/` (`.gitignore` blocks them).

### Common problems

| Problem | Fix |
|---|---|
| `can't open file ...\scripts\download_dataset.py` | Wrong folder. Run `cd DSA-Project`, or open the `DSA-Project` folder in VS Code. |
| `cmake` or `g++` is "not recognized" | `C:\msys64\ucrt64\bin` is not on `Path`, or VS Code was not restarted. |
| `g++ --version` shows 6.x | Old MinGW comes first on `Path`. Remove `C:\MinGW\bin` and restart VS Code. |
| `Error: cannot open data/cases.jsonl` | Full dataset not downloaded yet (Step 6). Use the sample. |
| Terminal looks frozen | You clicked inside it ("Select" mode). Press `Esc`. |
| A test or `CHECK` fails after `git pull` | Recompile (`cmake --build build`), then build the indexes again. |
| `cannot listen on port 8080` | Another program (or an old `server`) uses the port. Stop it, or give another port: `build/server index_sample 8090`. |
| `semantic search is off: no vectors.bin` | Run `python scripts/download_glove.py index` (Step 8). |
| `vectors.bin: made for another lexicon` | The index was built again: run `python scripts/download_glove.py index` again (no new download). |
| `ERROR: no GitHub token` (pack_index.py --upload) | Make a token (see section 13) and set it: `$env:GITHUB_TOKEN = "<token>"`, in the same terminal. |
| `added.bin was made for another index` or `... is in the lexicon but in no barrel` | An index folder with added cases is mixed with files of another build. Build the index again (Step 5 / 7), then add the cases again from `added.jsonl`. |

### Project structure

```
DSA-Project/
  CMakeLists.txt          build instructions for CMake (C++17, -O2)
  Dockerfile              builds the Linux image that runs online (section 14)
  .dockerignore           files that are not sent to Docker
  render.yaml             settings for Render (not used now, see section 14)
  .gitignore              keeps data/, index/ and build/ out of Git
  .gitattributes          keeps .jsonl files byte-for-byte identical on every machine
  scripts/
    download_dataset.py     downloads the dataset and builds data/cases.jsonl
    check_download.py       shows if the download is running, paused or finished
    test_one_volume.py      quick check that one volume can be downloaded
    download_glove.py       downloads the GloVe word vectors, writes index/vectors.bin
    pack_index.py           makes, checks and uploads the index package for deployment
  include/                C++ header files
    binary_io.h             helpers to write/read numbers in binary files
    docindex.h              document index
    tokenizer.h             tokenizer
    lexicon.h               lexicon
    forward_index.h         forward index
    inverted_index.h        inverted index
    barrels.h               barrels (inverted index split by wordID range)
    search.h                search and ranking (and autocomplete of a query)
    trie.h                  trie of all words, for autocomplete
    semantic.h              word vectors and cosine similarity, for semantic search
    indexer.h               the steps that index one case (build_index and add_cases)
    added.h                 added barrel: word lists of cases added after build_index
  src/
    build_index.cpp         main program: builds and checks all index files
    search_main.cpp         search program: search the index from the terminal
    autocomplete_main.cpp   autocomplete program: finish typed words from the terminal
    server_main.cpp         web server: serves web/ and answers /api/... requests with JSON
    similar_main.cpp        similar-words program: the words most similar to a word
    add_cases_main.cpp      add-cases program: adds new cases to a finished index
    docindex.cpp, tokenizer.cpp, lexicon.cpp, forward_index.cpp, inverted_index.cpp,
    barrels.cpp, search.cpp, trie.cpp, semantic.cpp, indexer.cpp, added.cpp
  tests/
    test_tokenizer.cpp, test_lexicon.cpp, test_forward_index.cpp, test_inverted_index.cpp,
    test_barrels.cpp, test_search.cpp, test_trie.cpp, test_semantic.cpp,
    test_indexer.cpp, test_added.cpp, test_add_cases.cpp
  third_party/
    json.hpp                nlohmann/json 3.11.3 (MIT licence)
    httplib.h               cpp-httplib 0.70.0, web server (MIT licence, httplib_LICENSE.txt)
  web/                    the web page (plain HTML, CSS, JavaScript; served by build/server)
    index.html              the page: home, results, case reader
    assets/                 app.css, app.js, demo-data.js (used if the server is off), hero image
  sample/
    sample.jsonl            first 200 cases (in Git)
  data/                   (not in Git) downloaded zips + cases.jsonl, glove/ (GloVe vectors)
  index/                  (not in Git) index files of the full dataset (+ vectors.bin)
  index_sample/           (not in Git) index files of the sample
  build/                  (not in Git) compiled programs
  deploy/                 (not in Git) index packages made by pack_index.py
```

---

# Part 3: The work done, explained

All index parts are built by **one program**, `build_index`, in **one pass** over the cases.
It reads one case at a time (the whole dataset is never in memory):

```
case (one line of cases.jsonl)
  -> document index : gets its docID, stores title, date, court, ...
  -> tokenizer      : cleans name + head matter + opinions into words
  -> lexicon        : every word gets a wordID, its counts go up
  -> forward index  : the case's words and positions are written to disk

after the last case:
  -> inverted index : the forward index is turned around (word -> cases)
  -> barrels        : the inverted index is cut into files of about 32 MB by wordID range
```

At the end it checks its own output and prints one `CHECK OK` line per part.
`.bin` files are used by the program; `.txt` files show the same data as readable text.

A second program, `search`, loads these files and answers queries (section 8). A third,
`autocomplete`, finishes the word being typed (section 9). A fourth, `server`, answers the
same questions over HTTP and serves the web UI (section 10). Semantic search (section 11) adds the
GloVe word vectors, which a Python script downloads into `vectors.bin`. A fifth program,
`add_cases`, adds new cases to a finished index without rebuilding it (section 12).

## 1. Dataset download

**What it is:** a Python script (standard library only) that downloads the Arkansas cases
from the Caselaw Access Project and saves them as one file, `data/cases.jsonl`, with one
case per line.

**How it is done:**

- Downloads all 479 volume zips (375 Supreme Court `ark` + 104 Court of Appeals `ark-app`)
  into `data/raw/`. Already downloaded zips are skipped, and failed downloads are retried.
- Drops cases whose opinion text has fewer than 100 words.
- Saves the first 200 kept cases as `sample/sample.jsonl` (stored in Git).
- Prints a summary of what was downloaded, skipped and failed.

**Commands:**

```
python scripts/test_one_volume.py               optional: check the source works (1 volume)
python scripts/download_dataset.py --limit 2    optional: test run, 2 volumes per court
python scripts/download_dataset.py              full download
python scripts/check_download.py                progress, from a second terminal
```

**Result:**

| | |
|---|---|
| Volumes downloaded | 479 / 479 |
| Cases seen / skipped / kept | 55,102 / 743 / **54,359** |
| `data/cases.jsonl` size | 744 MB |

## 2. Document index

**What it is:** a list of all cases with their basic details. Each case gets a number, its
**docID** (0, 1, 2, ... in file order). For each docID it stores the CAP id, title, citation,
date, court, PageRank percentile, number of opinion words, and **where the case is** in
`cases.jsonl` (byte offset and length). This is the *Document Index* from the Google paper.

It is used to show search results (title, date, court), to give ranking its metadata, and
to open the full text of one case without reading the whole file.

**How it is done:** when `build_index` reads a case, it stores its details and the byte
position where the case's line starts.
Code: `include/docindex.h`, `src/docindex.cpp`.

**Commands:** built by `build_index` (Step 5 / Step 7). It must print:

```
CHECK OK: docindex loads back identically and offsets point to the right cases
```

The check reloads `docindex.bin`, compares every case, and jumps to the stored offsets of the
first, middle and last case to confirm the right case is there.

**Result:** files `docindex.bin` and `docindex.txt`. Example lines from `docindex.txt`:

```
# docID  capId    offset  length  date      court    pagerank  words  citation   title
0        8728242  0       20056   18370100  Supreme  0.9507    2447   1 Ark. 11  Goings v. Mills
1        8728246  20057   2329    18370100  Supreme  -1.0000   198    1 Ark. 19  McKee v. Murphy
```

(`date` is `YYYYMMDD`, `00` = unknown month or day; `pagerank -1` = no value.)

| | |
|---|---|
| Cases | 54,359 (48,463 Supreme Court, 5,896 Court of Appeals) |
| Cases without PageRank | 1,531 |
| `docindex.bin` / `docindex.txt` | 4.0 MB / 5.2 MB |

## 3. Tokenizer

**What it is:** cleans text into a list of words (tokens). Each word gets a position and a
flag saying whether it started with a capital letter. The same tokenizer will clean search
queries, so query words always match the words in the index.

```
Input : The appellant's motion for a new trial was DENIED. See Smith v. State (1968).
Tokens: the@0^ appellant@1 motion@2 for@3 a@4 new@5 trial@6 was@7 denied@8^
        see@9^ smith@10^ v@11 state@12^ 1968@13          (^ = started with a capital)
```

**How it is done:** these rules:

| # | Rule | Example |
|---|---|---|
| 1 | Join a word broken by a hyphen at a line end | `negli-` + new line + `gence` → `negligence` |
| 2 | Anything that is not a letter or digit separates words | `41-2203` → `41`, `2203` |
| 3 | Remember if the word started with a capital, then lowercase it | `DENIED` → `denied` (capital) |
| 4 | Remove a possessive 's (straight `'` and curly `’`) | `appellant’s` → `appellant` |
| 5 | Drop words over 30 characters and numbers over 4 digits (years are kept) | `123456` dropped, `1968` kept |
| 6 | Keep stop words (`the`, `and`, ...), because multi-word search must match all words | `data structures and algorithms` → 4 words |
| 7 | No stemming | `motions` and `motion` stay different |
| 8 | Positions continue across the name, head matter and opinions of one case | |

Code: `include/tokenizer.h`, `src/tokenizer.cpp`.

**Commands:**

```
build/test_tokenizer                      20 unit tests, must end with "20 passed, 0 failed"
build/test_tokenizer data/cases.jsonl     optional: tokenize the whole dataset, print statistics
```

**Result:** 104,633,367 tokens and 221,742 distinct words in the full dataset.

## 4. Lexicon

**What it is:** a dictionary of every distinct word. Each word gets a number, its **wordID**,
in the order words first appear. For each word it also stores:

| Count | Meaning | Example: `negligence` |
|---|---|---|
| **df** (document frequency) | in how many cases the word appears | 6,635 cases |
| **cf** (collection frequency) | how many times it appears in total | 42,941 times |

The indexes store 4-byte wordIDs instead of whole words. A search turns its words into
wordIDs here, and ranking uses df (a rare word says more about a case than "the").
This is the *Lexicon* from the Google paper.

**How it is done:** for every word of every case: a new word gets the next free wordID; cf
goes up by 1; df goes up by 1 only the first time the word is seen in that case. A hash map
(`std::unordered_map`, word → wordID) finds a word's ID in constant time on average.
Code: `include/lexicon.h`, `src/lexicon.cpp`.

**Commands:**

```
build/test_lexicon        10 unit tests, must end with "10 passed, 0 failed"
```

and `build_index` (Step 5 / Step 7) must print `CHECK OK: lexicon ...`. The check confirms
that the file loads back identically, the sum of all cf values equals the total number of
tokens, every word has 1 ≤ df ≤ cf, and every word maps back to its own wordID.

**Result:** files `lexicon.bin` and `lexicon.txt`. Example lines from `lexicon.txt`:

```
# wordID  word        df      cf
0         goings      20      24
1         against     38761   152661
1319      negligence  6635    42941
11184     theft       1767    5197
```

| | |
|---|---|
| Distinct words | 221,742 |
| Words in only one case | 120,502 (mostly names, typos, scanning errors) |
| Most frequent words | the (8.9 million times), of, to, and, in, that, a, was, for, is |
| `lexicon.bin` / `lexicon.txt` | 3.8 MB / 4.3 MB |

## 5. Forward index

**What it is:** for every case, which words it contains and where. For each docID it stores
the number of words in the case and a list of `wordID → hits`. A **hit** is one occurrence of
a word. Example from `forward.txt`:

```
docID 0  tokens 3377  words 639  Goings v. Mills
  0   goings    4    0^T 3^ 1416^ 3366^
  1   against   5    1T 4 757 950 1914
  7   court     70   10^ 135^ 153 220^ ...
```

The `goings` line means: wordID 0, 4 hits, at positions 0, 3, 1416 and 3366
(`^` = capital, `T` = in the case title). Each hit is packed into 4 bytes:

| Bits | Meaning |
|---|---|
| 31 ... 2 | position of the word in the case |
| 1 | title flag: the word is in the case name (counts more in ranking) |
| 0 | capital flag: the word started with a capital letter |

It is the input for the inverted index, and its positions allow searching for words close
together. This is the *Forward Index* from the Google paper.

**How it is done:** for each case, every token gets its wordID; the tokens are sorted by
wordID (this groups each word's hits together, in position order); and the case's record is
**written to `forward.bin` immediately**, with its start position saved in `forward_off.bin`.
So only one case is in memory at a time, and any case can be read directly.
Code: `include/forward_index.h`, `src/forward_index.cpp`.

**Commands:**

```
build/test_forward_index    19 unit tests, must end with "19 passed, 0 failed"
```

and `build_index` (Step 5 / Step 7) must print `CHECK OK: forward index ...`. The check
confirms that every word of every case is stored exactly once, lists are sorted, df and cf
counted from the forward index equal the lexicon for every word, and the first, middle and
last records match their case text tokenized again.

**Result:** files `forward.bin` (all cases), `forward_off.bin` (docID → record position) and
`forward.txt` (first 20 cases only; all cases as text would be over 1 GB).

Layout of `forward.bin` (4-byte little-endian numbers):

```
["FWDI"] [number of cases]
for every case:  [docID] [numTokens] [numWords]
                 numWords times: [wordID] [numHits] [hit] [hit] ...
```

| | |
|---|---|
| Hits stored | 104,633,367 (= total tokens) |
| `forward.bin` / `forward_off.bin` | 649 MB / 435 KB |

## 6. Inverted index

**What it is:** for every word, the list of cases that contain it and where. For each wordID
it stores the number of cases (= df) and a list of `docID → hits`, sorted by docID. The hits
are the same 4-byte hits as in the forward index (position, title flag, capital flag).
Example from `inverted.txt`:

```
wordID 0  goings  df 20  cf 24
  0     4    0^T 3^ 1416^ 3366^
  ...
```

The `goings` block means: the word is in 20 cases and appears 24 times in total; in case 0
it appears 4 times, at positions 0, 3, 1416 and 3366 (`^` = capital, `T` = in the case
title). It is the forward index "turned around":

```
Forward index:   case 0    -> goings, against, mills, court, ...
Inverted index:  "court"   -> case 0, case 1, case 5, ...   (with positions)
```

This is what makes search fast: to search "negligence", the engine finds its wordID in the
lexicon, jumps to that word's list using the offset table, and reads only that list.
This is the *Inverted Index* from the Google paper.

**How it is done:** the lexicon already knows df and cf for every word, so the exact size of
every word's list (`8 + 8 × df + 4 × cf` bytes) and its place in the file are known
**before** reading the forward index. The words are split into consecutive wordID ranges
(batches) whose lists fit in a 256 MB buffer. For each batch, `forward.bin` is read once from
start to end, and every hit of a word in the batch is copied straight to its final place in
the buffer. The cases are read in docID order, so every list comes out sorted by docID with
no sorting at all. The buffer is then appended to `inverted.bin`.

- The buffer never grows past 256 MB, however big the dataset is. A word whose list alone
  is bigger than the buffer gets a batch of its own.
- Each case's words are sorted by wordID in the forward index, so a binary search finds the
  first word of the batch in each case.
- If the forward index and the lexicon do not match (a list ends up too full or not full),
  the build stops with an error.
- The lists are stored in wordID order with an offset table, so the file can be cut into
  barrels at wordID boundaries (section 7).

Code: `include/inverted_index.h`, `src/inverted_index.cpp`.

**Commands:**

```
build/test_inverted_index    23 unit tests, must end with "23 passed, 0 failed"
```

The tests build the index of 4 small cases once with a large buffer (1 batch) and once with
a 1-byte buffer (one batch per word); both files must be byte-for-byte identical.

`build_index` (Step 5 / Step 7) must print `CHECK OK: inverted index ...`. The check confirms
that:

- every word's list has df cases and cf hits (equal to the lexicon), docIDs strictly
  increasing, hits sorted by position, and the total number of hits equals the total tokens,
- a checksum over every (word, case, hit) is the same in the forward and the inverted index,
  so both hold exactly the same hits,
- for the last, middle and first word, the list read by jumping to its offset matches the
  forward index record of every case in it.

**Result:** files `inverted.bin` (all words), `inverted_off.bin` (wordID → list position) and
`inverted.txt` (first 30 words, at most 10 cases and 10 positions each).

Layout of `inverted.bin` (4-byte little-endian numbers):

```
["INVI"] [number of words]
for every word:  [wordID] [numDocs]
                 numDocs times: [docID] [numHits] [hit] [hit] ...
```

| | |
|---|---|
| Words (lists) | 221,742 |
| (word, case) pairs | 28,785,040 |
| Hits stored | 104,633,367 (= total tokens, same as the forward index) |
| Batches | 3 (each one reads `forward.bin` once), largest buffer 255 MB |
| `inverted.bin` / `inverted_off.bin` | 651 MB / 1.8 MB |
| Inverted index build time | about 11 s |

`inverted.bin` is almost exactly as big as `forward.bin`: it holds the same hits and the same
(word, case) pairs, only with one 8-byte header per word instead of one 12-byte header per
case.

## 7. Barrels

**What it is:** the inverted index cut into smaller files called **barrels**. Each barrel
holds the lists of one **range of wordIDs**, and a small lookup table, `barrels.bin`, says
for every word which barrel holds its list and where the list starts in that barrel:

```
inverted.bin:  word 0 ...................................................... word 221741  (651 MB)
barrels:       barrel_000 | barrel_001 | barrel_002 | ... | barrel_012 | ... | barrel_019
               words 0-26 | "of"       | "the"      |     | 1188-1690  |     | 40121-221741
barrels.bin:   "negligence" = wordID 1319 -> barrel 12, its list starts at byte 10,334,676
```

A search opens only the barrel of each query word (about 33 MB), never the whole 651 MB
index. This is the *Barrels* idea from the Google paper, where every barrel also holds a
range of wordIDs. It also prepares for adding new cases (16 Dec): a new case only changes
the barrels of its words, not the whole index.

**How it is done:**

- `inverted_off.bin` already says where each list starts in `inverted.bin`, so the size of
  every list is known without reading it (`offset[w+1] - offset[w]`).
- The words are walked in wordID order. A barrel is closed as soon as the next word would
  make it bigger than the target (32 MB). The target is in **bytes**, not in words, so the
  barrels have similar sizes even though the lists are very different: the first barrel
  holds 27 very common words, the last one holds 181,621 rare words.
- A word whose list alone is bigger than the target gets a barrel of its own. That happens
  only to "the" (36 MB, barrel 2). Because "the" did not fit next to it, "of" (16.7 MB) is
  also alone in barrel 1.
- Each barrel is one consecutive piece of `inverted.bin`, so its lists are **copied in 4 MB
  blocks** without being decoded or rebuilt. The whole index is never in memory.
- Each barrel file starts with a 16-byte header (magic, barrel number, first wordID, number
  of words). The reader checks it, so a wrong or old barrel file is refused.
- Old `barrel_*.bin` files are deleted before building, so no stale barrel is left behind.
- Reading: `BarrelReader` loads only `barrels.bin` (12 bytes per word). `read(wordID)` opens
  that word's barrel, jumps to the list and reads it. It returns the same `PostingList` as
  `InvertedIndexReader`, so the search code can use either:

  ```cpp
  BarrelReader barrels;
  barrels.open("index");          // loads barrels.bin (2.7 MB)
  PostingList list;
  barrels.read(wordID, list);     // list.docs = every case with the word, with its hits
  ```

Code: `include/barrels.h`, `src/barrels.cpp`, the check in `src/build_index.cpp`. Done in
three parts: building the barrels (M. Aizaz Wajid), `BarrelReader` and its unit tests
(Umar Hayat Ali), and the check, measurements and this section (Umar Hayat Ali).

**Commands:**

```
build/test_barrels    19 unit tests, must end with "19 passed, 0 failed"
```

The tests split the index of 4 small cases with three targets (one barrel, one barrel per
word, mixed). Each time every list read through `BarrelReader` must equal `inverted.bin`,
the barrels must cover all wordIDs with no gap or overlap, and shared barrels must stay
within the target. They also check that old barrel files are removed and that a barrel
file with the wrong header, a missing folder or a wrong input file is refused.

`build_index` (Step 5 / Step 7) must print `CHECK OK: barrels ...`. The check confirms that:

- the barrels cover wordIDs 0 ... 221,741 in order, with no gap and no overlap,
- every barrel that holds several words is within the target size,
- all barrel files together (without their headers) are exactly as big as `inverted.bin`
  (without its header), so nothing is lost or doubled,
- for **every** word, the list read from its barrel is identical to its list in
  `inverted.bin`,
- for the last, middle and first word and the word with the longest list ("the"), jumping
  straight to the word gives the same list; it prints the barrel and the read time.

To see several barrels on the sample: `build/build_index sample/sample.jsonl index_sample 1`
(1 MB barrels, gives 5 barrels).

**Result:** files `barrel_000.bin` ... `barrel_019.bin` and `barrels.bin`.

Layout (4-byte little-endian numbers unless noted):

```
barrel_NNN.bin:  ["BARL"] [barrel number] [first wordID] [number of words]
                 then the lists of its words, exactly as in inverted.bin

barrels.bin:     ["BTBL"] [number of barrels] [number of words]
                 for every barrel:  [first wordID] [last wordID]
                 for every word:    [barrel number] [offset of its list in that barrel, 8 bytes]
```

| | |
|---|---|
| Barrels | 20 (target 32 MB) |
| Smallest / largest barrel | 16.7 MB ("of" alone) / 36.0 MB ("the" alone); the other 18 are 31-34 MB |
| Most words in one barrel | 181,621 (the last barrel: rare words with short lists) |
| All barrels together | 650,587,724 bytes of lists = `inverted.bin` without its header |
| `barrels.bin` | 2.7 MB, loaded in about 10 ms |
| Barrels build time | about 0.5 s |

Time to read one word's list (full dataset, measured; changes by a few ms between runs):

| Word | Cases | Barrel | From its barrel | From `inverted.bin` |
|---|---|---|---|---|
| negligence | 6,635 | 12 | 1.2 ms | 1.2 ms |
| theft | 1,767 | 17 | 7.1 ms | 10.3 ms |
| the (longest list) | 54,359 | 2 | 60 ms | 61 ms |

Reading from a barrel is as fast as from `inverted.bin`, because both jump straight to the
list. Even the longest list takes about 60 ms, far below the 500 ms limit for a search.

## 8. Search and ranking

**What it is:** finds the cases that contain **every** word of a query and lists the best
ones first. Example on the full dataset:

```
build/search index breach of contract

words: breach of contract
3351 cases contain every word, best 10 shown, search took 46.3 ms
  1. K.C. Properties of N.W. Arkansas, Inc. v. Lowell Investment Partners, LLC  (373 Ark. 14,
     2008-03-13, Supreme)  docID 48692  score 40.91
  ...
```

**How it is done:** `SearchEngine` (in `search.h` / `search.cpp`) loads `lexicon.bin`,
`docindex.bin` and the barrel table once (about 0.1 s), then for every query:

```
query "breach of contract"
  -> tokenizer : breach, of, contract           tokenizeQuery(), same cleaning as indexing
  -> lexicon   : their wordIDs                  a word in no case -> no result, word reported
  -> barrels   : the list of every word         BarrelReader::read(), only these lists are read
  -> intersect : cases that contain every word
  -> rank      : a score for every such case, keep the 10 best
```

- **All words must match**, also "and" and other common words (they are kept in the index).
  A word typed twice counts once.
- **Intersection:** every list is sorted by docID. The lists are taken from the shortest
  (rarest word) to the longest. The cases of the shortest list are the candidates; each next
  list only keeps the candidates it also contains, found by binary search from the last
  match on. So the work depends on the shortest list.
- **Ranking:** `score = relevance × proximity × early × metadata`

  | Part | Formula | Why |
  |---|---|---|
  | relevance | BM25 for every word: `idf × tf (k1 + 1) / (tf + k1 (1 - b + b × len / avgLen))`, `k1 = 1.2`, `b = 0.75`, `idf = log(1 + N / df)` | Word frequency: more hits count more, rare words count more, long cases do not win only by length |
  | title | in `tf`, a hit in the case title counts 5 times | A case named after the word is about it (the "fancy hits" of the Google paper) |
  | proximity | several words: `1 + (m - 1) / window`, window = smallest span of positions that holds every query word | Words next to each other ("breach of contract") count up to 2 times |
  | early | `1 + 0.2 × 100 / (100 + first position of a query word)` | Words at the start (title, headnotes) count a bit more |
  | metadata | `1 + 0.5 × PageRank + 0.2 × recency + 0.1 if Supreme Court` | 3 metadata fields: often cited cases, newer decisions and the higher court come first |

  All weights are constants at the top of `include/search.h`.
- The best results are kept with `std::partial_sort` (no full sort of all matches). Equal
  scores are ordered by docID, so the same query always gives the same order.

Code: `include/search.h`, `src/search.cpp`, `src/search_main.cpp`.

**Commands:**

```
build/test_search                          49 unit tests, must end with "49 passed, 0 failed"
build/search index negligence              one query
build/search index                         type queries, one per line (empty line quits)
```

(8 of the 45 tests are for autocomplete, see section 9, and 16 for semantic search, see
section 11.) The tests build a small index of 12
made-up cases. They check that exactly the cases with
every word are found (also with "and", capitals, punctuation, repeated and unknown words)
and that each ranking rule works: for every rule there are two cases that differ only in
that rule, and the one that must win has the higher docID (so a tie would fail the test).
Switching off any one rule (setting its weight to 0) makes its test fail.

**Result** (full dataset, measured):

| Query | Cases found | Time | Course limit |
|---|---|---|---|
| negligence | 6,635 | 3 ms | 500 ms |
| the (in every case, longest list) | 54,359 | 86 ms | 500 ms |
| breach of contract | 3,351 | 46 ms | 1.5 s |
| the of to and in (the 5 most common words) | 54,119 | 405 ms | 1.5 s |

Loading the index at the start takes about 0.1 s. Times change by a few ms between runs.

**Hot lists (cache in RAM):** the lists of the most common words are the longest ("the" is
36 MB) and are in almost every query, so reading them from disk was the slowest part of a
search, worst on the slow disk of the live site. `open()` now keeps the lists of the most
common words in RAM, as many as fit in 150 MB (`HOT_LIST_BYTES`; on the full dataset the 15
most common words), and `search()` uses them without reading or copying. Every other word is
still read from its barrel, and the added barrel is still read for every word. The results
are exactly the same (unit tests compare every case and score with and without hot lists).

| Query (full dataset) | Before | With hot lists |
|---|---|---|
| negligence | 12 ms | 7 ms |
| breach of contract | 61 ms | 11 ms |
| the of to and in | 577 ms | 200-245 ms |
| Server memory, peak | 198 MB | 294 MB (limit 2 GB) |

## 9. Autocomplete

**What it is:** suggests how to finish the word being typed, the most frequent words first.
Only the **last** word is completed; the text before it stays as typed. Example on the full
dataset:

```
build/autocomplete index Neg

10 suggestions in 0.030 ms
   1. negligence  (in 6635 cases)
   2. negligent  (in 3751 cases)
   3. neglect  (in 1852 cases)
   ...
```

```
build/autocomplete index breach of contr  ->  breach of contract, breach of contrary,
                                              breach of control, breach of controversy, ...
```

**How it is done:** a **trie** (prefix tree) of all 221,742 lexicon words. Each node is one
letter; the path from the root spells a prefix, and the node where a word ends stores its
wordID:

```
root ─ n ─ e ─┬ g ─ l ─ i ─ g ─ e ─ n ─┬ c ─ e     "negligence"
              │                        └ t         "negligent"
              └ w                                  "new"
```

- **Small nodes:** all nodes are in **one `std::vector`** and point to each other by index
  (4 bytes instead of an 8-byte pointer). A node keeps only its **first child** and its
  **next sibling**, so the children of a node are a short linked list (at most 36: a-z and
  0-9, the only characters the tokenizer keeps). One node is 20 bytes.
- **Building in one pass:** the words are sorted alphabetically first. Then each word shares
  its prefix with the one before, so the child needed is always the **last child added** or
  a new one: every word is inserted in O(length) with no searching. The nodes come out in
  depth-first order (a child always has a higher index than its parent).
- **Best words per node:** every node keeps its 10 best words (highest df, then highest cf,
  then alphabetical), computed **once** after building. The nodes are visited from the last
  to the first, so every child is done before its parent, and a node's best words are the
  best of its own word and its children's best 10. All these lists are stored one after
  another in one more vector.
- **A suggestion** only spells the prefix (O(prefix length × 36) steps) and copies that
  node's list. It never looks at the thousands of words below the node, so "t" (the prefix
  of 10,620 words) is as fast as "negligen". Asking for more than 10 words walks the whole
  subtree instead.
- `SearchEngine::open()` builds the trie from the lexicon it already loads (no new index
  file), and `SearchEngine::complete(typed, k)` finds the last word of `typed` (the letters
  and digits at its end, like the tokenizer), suggests for it, and puts the text before it
  back. Nothing is suggested after a space or punctuation, so the user finished that word.

Code: `include/trie.h`, `src/trie.cpp`, `complete()` in `src/search.cpp`,
`src/autocomplete_main.cpp`. Done by M. Aizaz Wajid.

**Commands:**

```
build/test_trie                         24 unit tests, must end with "24 passed, 0 failed"
build/autocomplete index neg            complete one text
build/autocomplete index                type text, one line at a time (empty line quits)
build/autocomplete index --bench        time a suggestion for every prefix (1-5 letters) of every word
```

`test_trie` checks the trie (every word found, prefixes that are not words not found, shared
prefixes share nodes: an exact node count) and the order of suggestions (df, then cf, `k`,
capitals, empty prefix, unknown prefix). Then it builds a trie of 3,000 generated words with
many shared prefixes and compares `suggest()` with a **brute-force** answer (look at every
word, sort) for every prefix and `k` = 1, 3, 10, 11, 50, 5000: 33,678 comparisons, all equal.
`test_search` has 8 more tests for `complete()` on its 12 cases (last word only, text before
it kept, capitals, nothing after a space or punctuation) and 4 for `suggestLastWord()`, used by
`/api/suggest` (words with their df, a hyphen or comma also ends a word, same order as
`complete()`).

**Result** (full dataset, measured):

| | |
|---|---|
| Words in the trie | 221,742 |
| Nodes | 538,356 (2.4 per word: shared prefixes) |
| Memory | 13.6 MB (10.3 MB nodes + 3.3 MB best-word lists) |
| Build time | about 0.18 s, once when the engine starts |
| Prefixes timed (`--bench`) | 157,149: every prefix of 1-5 letters of every word |
| Time per suggestion | 0.001 ms on average, slowest 0.2-2 ms (course target: under 100 ms) |

Times change between runs; the slowest single call is usually the laptop pausing the program,
not the trie (all 157,149 suggestions together take about 0.15-0.2 s).

## 10. Web server and web UI

**What it is:** the search engine in the browser. `build/server` loads the index **once**,
serves the web page from `web/` and answers its requests with JSON, so every search and every
key press is answered from memory. Open **http://localhost:8080** after starting it.

```
build/server <index folder> [port] [cases.jsonl] [web folder]
build/server index                              full dataset (cases: data/cases.jsonl, page: web/)
build/server index_sample 8080 sample/sample.jsonl
```

The port can also come from the `PORT` environment variable (for deployment). Examples of
the JSON answers on the sample:

```
build/server index_sample                 (port 8080; build/server index_sample 8090 for another)

GET /api/suggest?q=Breach of Con&k=3
{"ms":0.014,"prefix":"con","suggestions":[{"df":151,"word":"contra"},{"df":116,"word":"considered"},{"df":110,"word":"consideration"}]}

GET /api/search?q=negligence&n=2      (the real answer is on one line, keys sorted; snippets left out)
{"ms":0.24,"query":"negligence","words":["negligence"],"unknownWords":[],"totalMatches":13,
 "results":[{"rank":1,"docID":133,"title":"Palmer v. Ashley","citation":"3 Ark. 75",
             "date":"1840-07-00","court":"Supreme","score":10.13},
            {"rank":2,"docID":116,"title":"Jones v. Buzzard","citation":"2 Ark. 415",
             "date":"1840-07-00","court":"Supreme","score":9.44}]}
```

| Endpoint | Answer |
|---|---|
| `GET /api/health` | `{"status":"ok","cases":200,"words":17516,"loadMs":21.2}`: the server is up and what it loaded |
| `GET /api/suggest?q=TEXT` | up to 10 ways to finish the last word of `TEXT` (section 9), most frequent first, each with its df (`{"word":"negligence","df":6635}`); `prefix` = the last word, lowercase |
| `GET /api/suggest?q=TEXT&k=N` | up to `N` suggestions, `N` from 1 to 50 |
| `GET /api/stats` | cases, words, first and last year, whether word vectors are loaded |
| `GET /api/case/ID` | the full case: title, citation, date, court, PageRank, head matter and every opinion (added cases too, from `added.jsonl`) |
| `POST /api/add` | add cases (section 12): body = one case or an array of cases (`Content-Type: application/json`) or one plain-text case (`text/plain`); answer `{"added":1,"firstDocID":200,"newWords":3,"skipped":[],"cases":201,"ms":25.7}`. Only from this computer, or with `ADD_TOKEN` (see below) |
| `GET /api/search?q=QUERY` | the 10 best cases that contain every word of `QUERY` (section 8): rank, docID, title, citation, date, court, score; plus the cleaned `words`, the `unknownWords` (in no case, so no match), `totalMatches` and the search time `ms`; each result also has a `snippet` of the case text with the query words in `<mark>` |
| `GET /api/search?q=QUERY&n=N` | the `N` best cases, `N` from 1 to 50 (`size=N` is the same) |
| `GET /api/search?...&page=P` | page `P` of the results (`rank` continues: page 2 with `n=10` starts at rank 11) |
| `GET /api/search?...&semantic=1` | with similar words (section 11); `added` lists them (word, for which query word, similarity) |

**How it is done:**

- [cpp-httplib](https://github.com/yhirose/cpp-httplib) (`third_party/httplib.h`, one
  header, MIT licence) is the HTTP server. On Windows it also needs the socket library
  `ws2_32` and threads, added to the `server` target in `CMakeLists.txt`.
- `main()` opens a `SearchEngine` (section 8), which also builds the trie, before the server
  starts. A missing or wrong index folder stops the program with the same error as `search`.
- `/api/suggest` calls `SearchEngine::suggestLastWord(q, k)`. It finds the last word by the
  same rule as `complete()` (the letters and digits at the end, so `breach of con`,
  `breach-con` and `contract,con` all complete `con`; nothing after a space) and returns the
  trie's words with their df, so no second lexicon lookup is needed. `complete()` itself
  uses `suggestLastWord()`, so the two can never disagree. The server answers requests on
  several threads; that is safe because both are `const` and only read the trie.
  (There was a second endpoint, `/api/complete`, that gave the same suggestions as whole
  query texts. It was removed so there is one autocomplete endpoint; the one kept is the one
  the web page uses.)
- `/api/search` calls `SearchEngine::search(q, n)`, the same search and ranking as
  `build/search`, so both give the same cases in the same order. `search()` is **not**
  `const`: it reads the barrel files through the engine's own state. So a `std::mutex` lets
  only **one search run at a time**; other search requests wait for it. Suggestions do not
  wait, because `/api/suggest` does not take the lock. The title, citation, date and court of
  each result come from the document index (section 2), which is only read.
- JSON is written with nlohmann/json (`third_party/json.hpp`).
- Wrong requests do not crash the server:

  | Request | Answer |
  |---|---|
  | `/api/suggest`: `q` missing or empty, or ending in a space | `200`, empty `suggestions` |
  | `/api/search`: `q` missing, empty or only punctuation | `200`, empty `words` and `results` |
  | `/api/search`: a word in no case | `200`, the word in `unknownWords`, no `results` |
  | `q` longer than 200 characters | `400`, `{"error":"q is longer than 200 characters"}` |
  | `k` not a whole number from 1 to 50 | `400`, `{"error":"k must be a whole number from 1 to 50"}` |
  | `n` not a whole number from 1 to 50 | `400`, `{"error":"n must be a whole number from 1 to 50"}` |
  | `page` not a whole number from 1 to 1000 | `400`, `{"error":"page must be a whole number from 1 to 1000"}` |
  | bytes in `q` that are not valid UTF-8 | `200`; they are written as `�` in the JSON instead of failing |
  | very long URL (over about 8 KB) | `414`, refused by cpp-httplib |
  | unknown path | `404` |
  | `/api/add`: body not valid JSON, empty text, or an empty array | `400` |
  | `/api/add`: another `Content-Type` | `415` |
  | `/api/add`: from another computer without `ADD_TOKEN`, or a wrong `X-Add-Token` | `403` |
  | `/api/add`: body over 20 MB | `413`, refused by cpp-httplib (bigger files: `build/add_cases`) |

- Every request is printed on one line: status, path and `q`.
- **Snippets:** for each case on the asked page, `/api/search` reads the case's line from
  `cases.jsonl`, or from `added.jsonl` for an added case (the document index knows its byte offset) and cuts about 32 words where the
  most different query words are close together. Everything except `<mark>` is HTML-escaped.
- `/api/case/ID` reads the same line and returns the head matter and opinions. A case is only
  shown if its CAP id matches the document index, so a wrong `cases.jsonl` cannot show the
  wrong case. Without `cases.jsonl` search still works, only snippets and full cases are off.
- **The web page** (`web/index.html`, `web/assets/`) is plain HTML, CSS and JavaScript, no
  framework. It has four views with addresses that can be shared and work with the back
  button: home (`#/`), results (`#/search?q=...`), the case reader (`#/case/ID?q=...`) and
  adding a case (`#/add`).
  - Home: the search box with autocomplete (keys ↑ ↓ Enter Esc), example queries, the
    numbers of the index.
  - Results: one line with the match count, time and page, result cards with a snippet, the
    citation, date and court, and how well the case matches compared with the best result.
  - **Include similar words** (home and results): a switch that sends `semantic=1`. The results
    say which words were added, e.g. "Also searched: stole, stealing for stolen", and the added
    words are highlighted too. `stolen automobile`: 309 cases without, 461 with it. The switch
    is hidden if the server has no `vectors.bin`.
  - **Add a case:** a form (name, court, date, citation, text) that sends the case to
    `POST /api/add` and then links to the new case. On the live site it asks for the access
    key (`ADD_TOKEN`); on your own computer no key is needed.
  - Case reader: the case typeset like a law report, with citation, date, court and how often it is cited (PageRank),
    long head matter folded, the query words highlighted and a "next / previous match" button.
  - If the server cannot be reached (e.g. `index.html` opened as a file), the page uses
    built-in demo data and says so in a small label.

Code: `src/server_main.cpp`, the `server` target in `CMakeLists.txt`, `web/`. Server by
Tahreem Zafar (`/api/health`, `/api/search` with ranks and input checks, `/api/suggest`
last-word rule, `k` and `suggestLastWord()`);
snippets, pages and `semantic=1` in `/api/search`, `/api/suggest`, `/api/case`, `/api/stats`
and the web page by Umar Hayat Ali.

**Commands:**

```
build/server index_sample 8080 sample/sample.jsonl          start on the sample, open http://localhost:8080
build/server index                                          start on the full dataset
curl.exe "http://localhost:8080/api/health"
curl.exe "http://localhost:8080/api/suggest?q=negl"
curl.exe "http://localhost:8080/api/suggest?q=breach%20of%20contr&k=5"
curl.exe "http://localhost:8080/api/search?q=negligence"
curl.exe "http://localhost:8080/api/search?q=breach%20of%20contract&n=20"
```

(`%20` is a space in a URL; a browser adds it by itself.)

**Result** (sample, measured with `curl` on the same laptop, 10 requests per text):

| | |
|---|---|
| Server start (load index + build trie) | about 20-40 ms |
| `complete()` inside the server (`ms` in the answer) | 0.01-0.03 ms |
| Whole request seen by `curl` (connect + answer) | about 9-11 ms on average, at most about 24 ms |

Almost all of a request's time is the HTTP connection, not the trie, so it stays far below
the 100 ms target for a suggestion. On the full dataset the trie answers in about 0.001 ms
(section 9). The server start on the full dataset should take about 0.3 s (0.1 s to load
the index and 0.18 s for the trie, sections 8 and 9); not yet measured with the server.

Search through the server (sample, 10 requests per query; `/api/search` gives the same
cases in the same order as `build/search`):

| Query | Cases found | Search in the engine (`ms`) | Whole request seen by `curl` |
|---|---|---|---|
| negligence | 13 | 0.1-0.2 ms | about 14 ms on average, at most about 48 ms |
| breach of contract | 40 | 0.4-0.6 ms | about 14 ms on average, at most about 23 ms |
| the | 200 | about 1 ms | about 11 ms on average, at most about 24 ms |
| the of to and in | 200 | about 13 ms | about 22 ms on average, at most about 37 ms |

20 search requests sent at the same time all got status `200`, with the same answer as one
at a time. On the full dataset the engine's own search times are in section 8 (3-405 ms);
the server adds the HTTP connection to them.

Full dataset with the web page (measured with `curl`, warm cache):

| Request | Time |
|---|---|
| Server start (index, trie, word vectors) | about 0.4 s |
| `/api/search?q=breach of contract` (search part, `ms`) | about 50-60 ms |
| `/api/search?q=negligence`, whole request with 10 snippets | about 0.3 s |
| `/api/search?q=stolen automobile&semantic=1` | 461 cases instead of 309, search 42 ms |

## 11. Semantic search

**What it is:** a search that also finds cases with words **similar** to the query words.
Example on the full dataset:

```
build/search index --semantic stolen automobile

similar words added: stole (stolen 0.75) stealing (stolen 0.71) confiscated (stolen 0.71)
                     auto (automobile 0.86) motor (automobile 0.79) automotive (automobile 0.75)
461 cases contain every word, best 10 shown, search took 63.1 ms
```

Without `--semantic`, the same query finds 309 cases.

**How it is done:**

1. **Word vectors (GloVe).** The course requires the GloVe 6B 100d vectors from Stanford NLP:
   every English word is a list of 100 numbers, learned from how the word is used in 6
   billion words of text. Words used in the same way point in almost the same direction.
   `scripts/download_glove.py` (Python standard library only):
   - The zip `glove.6B.zip` (822 MB) holds 4 files; only the 100d one (134 MB packed) is
     needed. The script reads the zip's table of contents (its last 64 KB) and downloads
     **only the bytes of that file**, with HTTP range requests, in 4 parts at the same time.
     It tries Stanford NLP's own copy on Hugging Face first (about 1 MB/s for us) and then
     the Stanford GloVe page (20-50 KB/s for us, which would be about 1-2 hours). Its 100d
     file is 861 bytes longer than Stanford's; every line we compared is identical.
     The checksum stored in the zip is checked after unpacking.
   - It keeps only the vectors of our lexicon words and writes `index/vectors.bin`
     (wordID → 100 floats, plus the number of lexicon words, so a file made for another
     index is refused).
2. **Cosine similarity, written by us** (`include/semantic.h`, `src/semantic.cpp`):

   ```
   cosine(a, b) = (a · b) / (|a| × |b|)        1 = same direction, 0 = unrelated
   ```

   All vectors are in **one `std::vector<float>`** (row r = numbers r × 100 ... r × 100 + 99),
   with a wordID → row table, and each vector's length `|a|` is computed **once** at loading.
3. **`similarWords(word, k)`** compares the word with every other vector (86,803 × 100
   multiplications) and keeps the best `k` with a **min-heap of size k**: its top is the
   worst of the best k so far, so a word only enters if it beats the top (O(n log k), no full
   sort).
4. **In the search** (`SearchEngine::search(query, n, true)`, `src/search.cpp`), every query
   word becomes a **group**: the word and up to 3 similar words with cosine ≥ 0.7.

   ```
   "stolen automobile"  ->  (stolen OR stole OR stealing OR confiscated)
                            AND (automobile OR auto OR motor OR automotive)
   ```

   - A case must match **every group**, but any word of a group will do. Each group's lists
     are merged into one list sorted by docID, then the groups are intersected exactly like
     the words in section 8 (group with the fewest cases first).
   - **Lower weight:** in BM25, a hit of an added word counts `0.5 × similarity` of a hit of
     the typed word (each word with its own idf). So cases with the typed words come first,
     and a closer word counts more than a farther one.
   - Proximity and "early" use the hits of the whole group (e.g. "stolen auto" counts as the
     two query words next to each other).
   - Words in **more than half of all cases** (`the`, `of`, `court`, ...) are never expanded
     and never added: they would match almost every case.
   - A word is added only once (to the first query word that wants it).
   - Without `--semantic`, every group is one word, and the results are exactly those of
     section 8 (compared for 7 queries: identical output).
   - All limits are constants at the top of `include/search.h`. The similarity limit was 0.6
     first; on the full dataset that added words like "manslaughter" to "negligence" (0.68),
     so it is 0.7 now.

Code: `scripts/download_glove.py`, `include/semantic.h`, `src/semantic.cpp`, the semantic
part of `src/search.cpp`, `src/similar_main.cpp`. Done by M. Aizaz Wajid.

**Commands:**

```
python scripts/download_glove.py index index_sample   writes vectors.bin (Step 8)
build/test_semantic                       24 unit tests, must end with "24 passed, 0 failed"
build/similar index automobile            the 10 most similar words, and which ones are added
build/search index --semantic theft       semantic search (also in the typing mode)
```

`test_semantic` checks the cosine on vectors with known angles (same direction 1, right angle
0, opposite -1, 45° 1/√2, length does not matter), `similarWords` (order, `k`, ties, filter)
and compares it with a **brute-force** sort for every word of 595 random vectors. It also
checks that a missing, broken or foreign `vectors.bin` is refused. `test_search` has 16
tests for semantic search on 10 made-up cases with made-up vectors: which words are added
(the 3 best, not below 0.7, not common words), which cases are found, the ranking (typed word
first, then by similarity) and that nothing changes without `vectors.bin`.

**Result** (full dataset, measured):

| | |
|---|---|
| Lexicon words with a vector | 86,804 of 221,742 (39%), but they make up **99.4%** of all word occurrences (the others are rare: names, typos, scanning errors) |
| `vectors.bin` | 35.1 MB; 34.6 MB in memory, loaded in about 0.4 s |
| `similarWords(word, 10)` | 26 ms on average over 1,000 words (60-75 ms the slowest) |
| Peak memory of `search` with vectors | 121 MB ("breach of contract"), 196 MB ("the of to and in") |

Similar words (`build/similar index <word>`; **bold** = added by semantic search):

| Word | Most similar words (cosine) |
|---|---|
| automobile | **auto** 0.865, **motor** 0.793, **automotive** 0.754, automobiles 0.705, car 0.683, ... vehicle 0.659 (10th) |
| lawyer | **attorney** 0.848, **lawyers** 0.772, judge 0.728, **attorneys** 0.720 |
| negligence | **negligent** 0.800, misconduct 0.683, manslaughter 0.676, carelessness 0.664 |
| theft | **robbery** 0.744, **forgery** 0.742, **burglary** 0.742, fraud 0.732, larceny 0.729 |
| murder | **slaying** 0.828, **murders** 0.819, **rape** 0.811, kidnapping 0.795 |

(`judge` is not added for `lawyer`: it is in 29,867 of 54,359 cases, more than half.)

| Query | Cases found | With `--semantic` | Time | With `--semantic` |
|---|---|---|---|---|
| automobile | 3,953 | 6,022 | 7 ms | 37 ms |
| theft | 1,767 | 4,033 | 2 ms | 36 ms |
| stolen automobile | 309 | 461 | 4 ms | 58 ms |
| lawyer negligence | 172 | 1,928 | 10 ms | 81 ms |
| breach of contract | 3,351 | 6,621 | 153 ms | 260 ms |

Most of the extra time is `similarWords` (about 26 ms per query word). Times change between
runs and laptops.

**Limits:** GloVe measures how words are **used**, not what they mean, so a closely related
but different word can be as similar as a synonym: `murder` adds `slaying` and `murders`, but
also `rape` (0.811, see the table). The lower weight keeps the cases with the typed word at the top,
but such cases are found too. That is why semantic search is an option (`--semantic`), not
the default.

## 12. Adding documents

**What it is:** new cases are added to a **finished** index without running `build_index`
again, and can be searched at once. Example on the sample:

```
build/add_cases index_sample zebra.txt

index: 200 cases (0 of them added earlier), 17516 words, opened in 17 ms
added 1 cases (docIDs 200 ... 200), 3 new words
index now: 201 cases, 17519 words
time: 25.8 ms to add, 43.3 ms with opening the index  (under 1 minute)
```

Input files, by their ending:

| File | Cases |
|---|---|
| `.jsonl` | one case per line, in the format of `cases.jsonl` (a broken line is skipped and reported) |
| `.json` | one case (a JSON object) or a list of cases (a JSON array) |
| `.txt` | one case as plain text: first line = title, then optional `Date: YYYY-MM-DD` and `Court: ...` lines, then the text |

**How it is done:** the idea of the barrels (section 7) is used: a new case only changes the
lists of its own words, so only those are written, into one more small barrel.

```
new cases
  -> indexer        : the same steps as build_index (indexer.h): document index (next docIDs),
                      tokenizer, lexicon (known words: df/cf up; new words: next wordIDs)
  -> added barrel   : the new cases' word lists, in added.bin
  -> added.jsonl    : the cases' JSON lines (the document index points here, like into cases.jsonl)

search "breach contract":
  list of "contract" = its list in barrel_NNN.bin  +  its list in added.bin
                       (docIDs 0 ... 54358)            (docIDs 54359 ...)
```

- **The same indexing as `build_index`.** The per-case steps were moved out of
  `build_index.cpp` into `indexer.h` / `indexer.cpp` (`tokenizeCase`, `indexCase`), and
  `build_index` and adding both use them, so a case is cleaned and numbered the same way.
  The lexicon and the document index can simply grow after loading: a known word keeps its
  wordID, a new word gets the next one, a new case gets the next docID.
- **The big barrels are never changed.** New docIDs are always bigger than the built ones,
  so a word's list = its barrel list followed by its added list, still sorted by docID, without
  sorting (`SearchEngine::readList`). Words that only added cases have (wordID ≥ the words in
  the barrels) are only in `added.bin`.
- **The added barrel** (`include/added.h`, `src/added.cpp`) is small (only the added cases),
  so it is kept in memory as `wordID -> list` (`std::map`, in wordID order) and written again
  whole each time. Layout: `["ADDB"] [built cases] [built words] [added cases] [lists]`, then
  every list exactly as in `inverted.bin`. When it is loaded, it must fit the index (built
  words, built + added cases = cases in the document index), every docID in it must be an
  added case, and every word after the built ones must have a list; otherwise the index is
  refused with a message instead of giving wrong results.
- **Safe saving.** `SearchEngine::addCases` works on copies of the lexicon, document index and
  added barrel. It writes `lexicon.bin.tmp`, `docindex.bin.tmp` and `added.bin.tmp`, appends
  the cases to `added.jsonl`, and only then renames the `.tmp` files over the old ones. If
  writing fails, the engine and its files stay as they were.
- **After adding**, the trie (autocomplete), the average case length (BM25), the year range
  and the semantic-search df limit are updated, so a new word can be searched and suggested
  at once. `vectors.bin` is checked against the **built** words, so semantic search keeps
  working; added words just have no vector.
- **Skipped cases** (reported, not added): a CAP `id` that is already in the index (also from
  an earlier `add_cases` run), a case with no text, a value that is not a JSON object. A
  plain-text case has no CAP id, so it is never taken for a duplicate.
- **Building again:** `build_index` removes `added.bin` (it belongs to the old index) and says
  so if `added.jsonl` exists, so the cases can be added again from it.
- The forward index and `inverted.bin` are not changed: search only reads the barrels.

Code: `include/indexer.h`, `src/indexer.cpp`, `include/added.h`, `src/added.cpp`,
`addCases` / `readList` in `src/search.cpp`, `src/add_cases_main.cpp`. Done by Tahreem Zafar.

**Commands:**

```
build/add_cases index new_cases.jsonl            add the cases of a file (also several files)
build/add_cases index_sample zebra.txt           a plain-text case
build/test_indexer       24 unit tests, must end with "24 passed, 0 failed"
build/test_added         15 unit tests, must end with "15 passed, 0 failed"
build/test_add_cases     26 unit tests, must end with "26 passed, 0 failed"
```

`test_indexer` checks the per-case steps (field order, title hits, positions), that a saved
and loaded lexicon and document index keep growing correctly (known words keep their wordID,
df counts a new case once, new words get the next wordIDs) and the plain-text format.
`test_added` checks the added barrel: lists in docID order, saving and loading, more cases
after loading, and that a broken, cut-off or foreign `added.bin` is refused. `test_add_cases`
builds an index of 4 cases and adds cases to it: a new word is found and suggested at once,
a known word finds old and new cases, a query without new words gives the same result as
before, duplicates and empty cases are skipped, everything is the same after opening the
index again, a second batch continues the docIDs, semantic search still works, and a missing
`added.bin` is refused.

**Result** (sample, measured; changes by a few ms between runs):

| What was added | Cases | Time to add | With opening the index |
|---|---|---|---|
| `zebra.txt` (plain text) | 1 | 26 ms | 43 ms |
| all 200 sample cases again, with new CAP ids (4.4 MB) | 200 | 442 ms | 460 ms |

The course limit is 1 minute. On the **full dataset** one case takes about 0.25 s to add
(0.6 s with opening the index): every run also saves the bigger lexicon (221,742 words) and
document index (54,359 cases).

### Adding through the web server

`build/server` adds cases too, while it keeps answering searches:

```
curl.exe -X POST -H "Content-Type: text/plain" --data-binary "@zebra.txt" http://localhost:8080/api/add
curl.exe -X POST -H "Content-Type: application/json" --data-binary "@new_case.json" http://localhost:8080/api/add

{"added":1,"cases":201,"firstDocID":200,"ms":25.7,"newWords":3,"skipped":[]}
```

- `POST /api/add` takes one case or an array of cases as JSON, or one plain-text case (same
  format as `.txt` for `add_cases`), and calls `SearchEngine::addCases`. Skipped cases are
  listed in `skipped` with the reason, like in `add_cases`.
- **A read/write lock** (`std::shared_mutex`): adding replaces the lexicon, the document index
  and the trie, which every other request reads. Every request holds the lock **shared**, so
  searches and suggestions still run at the same time; `/api/add` holds it **alone**, so it
  waits for the running requests and the next ones wait the few ms until the cases are added.
  (`search()` still also takes its own lock, because it reads the barrels through one file.)
- **Who may add:** a public server must not let anyone write to its index. Without the
  `ADD_TOKEN` environment variable, only requests from this computer (`localhost`) may add.
  With `ADD_TOKEN` set (e.g. on Render), a request must send the same value in the header
  `X-Add-Token`; otherwise it gets `403`.
- **Added cases are shown like built ones:** `/api/case/ID` and the snippets read an added
  case from `<index>/added.jsonl` (the document index points there), and the case must have
  the same CAP id and title as in the index. This works even when the server has no
  `cases.jsonl`. `/api/stats` includes the added cases and their years.

Measured on the sample (with `curl` on the same laptop):

| | |
|---|---|
| `POST /api/add`, one case | about 25-45 ms (in `ms` of the answer; changes between runs) |
| 30 searches (`the of and`, 50 results) and 5 additions sent at the same time | all `200`; the 5 cases found right after |
| server started again | the added cases are still there (they are in the index files) |

Code: `/api/add` and `readCase` in `src/server_main.cpp`. Done by Tahreem Zafar.

**On the web page:** **Add a case** (top right) is a form for the same `/api/add` (section 10).
Note for the live site: its disk is reset when the server restarts or is built again, so cases
added there are lost then.

## 13. Deployment: the index package

**What it is:** the index the deployed server uses, as **one package to download**. The
Docker build on Render (Umar Hayat Ali) downloads and unpacks it, so it does not need the
745 MB dataset, the GloVe download or the 2-minute index build. One command makes it:

```
python scripts/pack_index.py --upload index-v1
```

The package is in the GitHub Release
[`index-v1`](https://github.com/UmarHayatAli/DSA-Project/releases/tag/index-v1), in
12 parts of 50 MB (`caselaw-index-full.tar.gz.000` ... `.011`), because GitHub cannot
continue a broken upload (see step 6). `curl` downloads the parts one after the other into
one file, which is then exactly `caselaw-index-full.tar.gz`:

```
curl -fL "https://github.com/UmarHayatAli/DSA-Project/releases/download/index-v1/caselaw-index-full.tar.gz.[000-011]" > caselaw-index-full.tar.gz
SHA-256 of the joined file: c754e0629bb932ed70125346e3020956079f542ed3142fa4332f2f696e5cc4b4
```

Unpacked in the project folder it gives `index/` and `data/cases.jsonl`, exactly the paths
the server reads by default, so the server starts with `build/server index` (the port comes
from Render's `PORT` variable). For example, in a Dockerfile (Linux):

```
RUN curl -fL "https://github.com/UmarHayatAli/DSA-Project/releases/download/index-v1/caselaw-index-full.tar.gz.[000-011]" > /tmp/index.tar.gz \
 && echo "c754e0629bb932ed70125346e3020956079f542ed3142fa4332f2f696e5cc4b4  /tmp/index.tar.gz" | sha256sum -c - \
 && tar -xzf /tmp/index.tar.gz && rm /tmp/index.tar.gz
CMD ["build/server", "index"]
```

**How it is done:** `scripts/pack_index.py` (Python standard library only) in 6 steps:

1. **Cases:** the full dataset (`data/cases.jsonl`), the first N cases (`--cases N`, written
   to their own file: the document index stores where each case is in **that** file, so the
   package must ship the same file), or the 200-case sample (`--sample`).
2. **Index:** `build/build_index` builds it with the current code into `deploy/work/index`,
   so the package always matches the server. All 5 `CHECK OK` lines are required.
3. **Word vectors:** `download_glove.py` adds `vectors.bin` (the GloVe file is downloaded
   only the first time).
4. **Pack only what the server reads.** `SearchEngine::open` reads the lexicon, the document
   index, the barrel table, the 20 barrels and `vectors.bin`; the server also reads
   `data/cases.jsonl` for snippets and whole cases. `forward.bin`, `inverted.bin`, their
   offset tables and the `.txt` files are only needed to **build** the index, so they are
   left out (1.3 GB less). The files go into `deploy/caselaw-index-full.tar.gz` (gzip,
   readable by `tar` on Linux and Windows), with `index/PACKAGE.txt` (number of cases,
   date, code commit) and a `.sha256` file with the checksum.
5. **Check it like the deployment will:** compare the checksum, unpack the package into an
   **empty** folder (`deploy/check`), start `build/server index` there (so only files from
   the package are used), send 8 real requests and read the server's memory from the
   operating system (Windows: peak working set; Linux: `VmHWM` in `/proc`). It fails if a
   request fails or if the server needs more than 80% of Render's 512 MB.
6. **Upload** (only with `--upload TAG`): makes the GitHub Release `TAG` if it does not
   exist and uploads the package through the GitHub API in **parts of 50 MB**, read straight
   from the package file, plus the `.sha256` of the whole package. On our line (0.3 MB/s)
   568 MB take about 30 minutes, and GitHub cannot continue an upload that breaks off, so
   a part GitHub already has (same size and SHA-256) is skipped: running the same command
   again after an interruption only sends the missing parts. At the end it writes the
   `curl` command and the checksum into the release text. It needs a GitHub token with
   write access to this repository: Settings → Developer settings → Fine-grained tokens,
   this repository, *Contents: Read and write*, then `$env:GITHUB_TOKEN = "<token>"` in
   PowerShell. The token is never printed. (It also works with a logged-in `gh` program.)

Code: `scripts/pack_index.py`, `deploy/` in `.gitignore`. Done by M. Aizaz Wajid.

**Commands:**

```
python scripts/pack_index.py --sample          200 cases: about 30 s, an 8.5 MB package
python scripts/pack_index.py                   full dataset: about 10 minutes
python scripts/pack_index.py --cases 10000     only the first 10,000 cases
python scripts/pack_index.py --check deploy/caselaw-index-full.tar.gz   only step 5
add --upload index-v1 to upload the package (step 6)
python scripts/pack_index.py --check deploy/caselaw-index-full.tar.gz --no-check --upload index-v1
                                               only upload a package made before (or continue an upload)
```

The upload was first tested against a small copy of the GitHub API on this laptop: the
sample package in 1 MB parts, with three uploads broken off half way. The script gave up on
that part with "run the same command again"; the second run skipped the parts already
there, finished the rest, and the parts joined by `curl` had the package's SHA-256. Then
it was used for the real release.

**Checked after the upload:** GitHub computes its own SHA-256 of every uploaded file; for
all 12 parts it is the same as for the same 50 MB of the local package, and the release
has no other files. Then, without a token (like the Docker build), `curl` downloaded
parts `[010-011]` through the public link and joined them: the 68,371,055 bytes are
exactly the end of the local package, and `caselaw-index-full.tar.gz.sha256` gives the
checksum above. (Our home line downloads from GitHub at only 0.09 MB/s, so the whole
package was not downloaded again here; Render's servers download much faster.)

**Result** (full dataset, measured on our laptop):

| | |
|---|---|
| Package (`caselaw-index-full.tar.gz`) | **568.4 MB** packed; 1,476 MB unpacked in 26 files |
| In the package | 696 MB index files (barrels 650 MB, `vectors.bin` 35 MB, lexicon, document index) + 780 MB `cases.jsonl` |
| Left out | 1,312 MB (forward and inverted index, `.txt` files) |
| Making it | build 100 s, vectors about 30 s, packing about 7 min (gzip in Python) |
| Unpacking it | about 30-40 s |
| Upload to GitHub | 28 min for the 12 parts (0.30 MB/s on our line), no part had to be sent again |

The server started from the unpacked package (step 5):

| Request | Answer | Time |
|---|---|---|
| `/api/health` | 54,359 cases, 221,742 words | 76 ms (first request) |
| `/api/suggest?q=negl` | negligence, negligent, neglect, ... | 1 ms |
| `/api/search?q=negligence` | 6,635 cases | 25 ms |
| `/api/search?q=negligence&semantic=1` | 7,266 cases, added "negligent" | 26 ms |
| `/api/search?q=the of to and in` (heaviest) | 54,119 cases | 820 ms |
| `/api/case/0`, `/api/stats`, the web page | all 200 | 1-26 ms |

| Server memory (RAM) | |
|---|---|
| After loading the index (1.5 s) | **128 MB** |
| Peak, after all requests (the heaviest search) | **207 MB** |
| Render free plan / course limit | 512 MB / 2 GB |

So the **full** index fits the free plan with about 300 MB to spare; no smaller subset is
needed. The memory was measured on Windows; Tahreem Zafar checks it again on Linux in Docker.

## 14. Docker image and the live site

**What it is:** the `Dockerfile` is the recipe for a small Linux system with our server, the
index and the web page inside. **Railway** builds it from GitHub and runs it:

**https://caselaw-search-production.up.railway.app**

The plan was Render, but Render asked for a bank card even for the free plan. Railway runs the
same `Dockerfile` without a card, so only the host changed, not the code.

**How it is done:** three stages, only the last one becomes the image:

1. **index:** downloads Aizaz's package (section 13), checks its SHA-256 and unpacks it. Docker
   keeps this stage, so a code change does not download it again on the same computer.
2. **compile:** compiles everything with g++ on Debian Linux and runs all 11 test programs.
   If one fails, the build stops.
3. **the image:** only `server`, `search`, `add_cases`, the index and `web/`. The server runs
   as a normal user, not as root.

The secret `ADD_TOKEN` for `POST /api/add` is set on Railway (service → Variables); it is
never in Git. `render.yaml` holds the same settings for Render, if we can use it later.

**Commands** (Docker Desktop must be running; needs about 12 GB of free disk):

```
docker build -t caselaw .
docker run --rm -p 8080:8080 caselaw          then open http://localhost:8080
docker run --rm -p 8080:8080 --memory 512m --cpus 0.1 caselaw     with Render's free limits
```

**On Railway:** New Project → Deploy from GitHub repo → this repository, branch `main`. It finds
the `Dockerfile` itself. Then Settings → Networking → Generate Domain makes the link.
On Render: New → Blueprint → this repository → Apply (asks for a card).

**Result of the live site** (full dataset, time of the search inside the server; each request
also takes about 0.5 s to travel from Pakistan to the server in the US):

| Request | Result |
|---|---|
| `/api/health` | 54,359 cases, 221,742 words, index loaded in 0.9 s |
| `negligence` / `breach of contract` | 31 ms / 73 ms |
| `the of to and in` (the heaviest) | 0.5-1 s |
| `POST /api/add` without the token | refused with `403` |

**Result of the image on a laptop**, limited to 512 MB RAM and 0.1 CPU like Render's free plan:

| | |
|---|---|
| Build, with the 568 MB download | 9 minutes, 11 of 11 tests pass on Linux |
| Start until the first answer | 12 s |
| Memory, highest | 296 MB |
| `negligence` / `breach of contract` | 6 ms / 720 ms |
| `the of to and in` (the heaviest) | **15 s** (0.8 s without the CPU limit) |
| `POST /api/add`, one case | 7.9 s; a wrong or missing token gets `403` |

**Limits:** Railway's free trial lasts 30 days from 13 Dec 2026 or until its $5 credit is used.
Cases added online are lost when the site restarts or is built again, so do not push to `main`
just before the viva.

Code: `Dockerfile`, `.dockerignore`, `render.yaml`. Done by Umar Hayat Ali.

## Whole build on the full dataset (measured)

| | |
|---|---|
| Build time, all parts together | about 50-60 s (depends on the laptop) |
| Peak memory (RAM) | 559 MB (limit: 2 GB) |
| Checks | 5 × `CHECK OK` (document index, lexicon, forward index, inverted index, barrels) |

---

## Data source and licences

- Case data: [Caselaw Access Project](https://case.law/) (Harvard Law School Library),
  reporters [ark](https://static.case.law/ark/) and [ark-app](https://static.case.law/ark-app/).
  Released under **CC0 1.0 Universal** (public domain). Not redistributed here (only the
  200-case sample is included).
- [nlohmann/json](https://github.com/nlohmann/json) 3.11.3, MIT licence
  (licence text at the top of `third_party/json.hpp`).
- [cpp-httplib](https://github.com/yhirose/cpp-httplib) 0.70.0, MIT licence
  (licence text in `third_party/httplib_LICENSE.txt`).
