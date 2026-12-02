// ---------------------------------------------------------------
// barrels.h
//
// BARRELS: the inverted index split into smaller files, each holding the
// lists of one RANGE of wordIDs.
//
//   inverted.bin :  word 0 ... word 221741                (one big file)
//   barrels      :  barrel_000.bin = words 0 ... a
//                   barrel_001.bin = words a+1 ... b   ...
//
// A search opens only the barrel that holds a word, never the whole index.
// This is the Barrels idea from the Google paper. It also prepares for
// adding new cases: a new case only changes the barrels of its words.
//
// HOW IT IS BUILT (no list is rebuilt, memory stays small):
//   inverted.bin already stores the lists in wordID order, and
//   inverted_off.bin says where each list starts. So the size of word w's
//   list is offset[w+1] - offset[w] (the last list ends at the end of the
//   file). The words are walked in wordID order; a new barrel starts when the
//   current one would grow past a target size (32 MB in build_index). A word
//   whose list alone is bigger than the target gets a barrel of its own (the
//   same rule as the inverted index batches). Because the target is in BYTES,
//   not in words, the barrels have similar sizes even though frequent words
//   like "the" have very long lists.
//   Each barrel is one consecutive byte range of inverted.bin, so its lists
//   are copied straight from inverted.bin in 4 MB blocks.
//
// Files written (all numbers little-endian u32 unless noted):
//
//   barrel_NNN.bin   (NNN = barrel number, 000, 001, ...)
//     [magic = "BARL"] [barrel number] [first wordID] [number of words]
//     then the lists of its words, exactly as in inverted.bin:
//       [wordID] [numDocs]
//       numDocs times:  [docID] [numHits] [hit] [hit] ...
//
//   barrels.bin      (the lookup table, small: loaded whole by the reader)
//     [magic = "BTBL"] [number of barrels] [number of words]
//     for every barrel:  [first wordID] [last wordID]
//     for every word:    [barrel number] [byte offset of its list in that barrel, u64]
//
// Reading the barrels (BarrelReader) is Part B of the barrels work.
// ---------------------------------------------------------------
#pragma once

#include <cstdint>
#include <string>

static const uint32_t BARREL_MAGIC = 0x4C524142;         // the letters "BARL"
static const uint32_t BARREL_TABLE_MAGIC = 0x4C425442;   // the letters "BTBL"
static const uint64_t BARREL_HEADER_BYTES = 16;          // magic, number, first wordID, words

// Path of barrel number `barrel` in folder `dir`, e.g. "index/barrel_007.bin".
std::string barrelPath(const std::string& dir, uint32_t barrel);

// Path of the lookup table in folder `dir`, i.e. "<dir>/barrels.bin".
std::string barrelTablePath(const std::string& dir);

// Numbers reported after building.
struct BarrelBuildStats {
    uint32_t numBarrels = 0;
    uint32_t numWords = 0;
    uint64_t totalListBytes = 0;      // all lists together (= inverted.bin without its header)
    uint64_t smallestBarrel = 0;      // list bytes of the smallest barrel
    uint64_t largestBarrel = 0;       // list bytes of the largest barrel
    uint32_t widestBarrel = 0;        // most words in one barrel
};

// Split inverted.bin into barrel files plus barrels.bin, all in `outDir`.
//   `targetBarrelBytes` = a barrel is closed before its lists would grow past
//   this size (a single bigger list gets a barrel of its own).
// Old barrel_*.bin files in `outDir` are removed first, so no stale barrel
// from an earlier build is left behind.
// Returns false (and a message in `error`) if a file cannot be read or
// written, or inverted.bin and inverted_off.bin do not belong together.
bool buildBarrels(const std::string& invBin, const std::string& invOff, const std::string& outDir,
                  uint64_t targetBarrelBytes, BarrelBuildStats& stats, std::string& error);
