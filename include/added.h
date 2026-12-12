// ---------------------------------------------------------------
// added.h
//
// ADDED BARREL: the word lists of the cases added AFTER build_index, so new
// cases can be searched without rebuilding the big index.
//
//   barrel_000.bin ... barrel_019.bin   lists of the built cases (never changed)
//   added.bin                           lists of the added cases only
//
// A search reads a word's list from its normal barrel AND from the added
// barrel and joins them. Added cases always get bigger docIDs than the
// built ones (docIDs continue: 54359, 54360, ...), so the joined list stays
// sorted by docID by simply appending, without sorting.
//
// New words (not in any built case) get the next wordIDs in the lexicon
// (wordID >= baseWords); they are only in the added barrel.
//
// The added barrel is small (only the added cases), so it is loaded into
// memory whole and rewritten whole when more cases are added: it is first
// written to added.bin.tmp and then renamed, so a crash while writing never
// leaves a half-written added.bin.
//
// File layout (all numbers little-endian u32):
//   added.bin:  ["ADDB"] [baseDocs] [baseWords] [added cases] [number of lists]
//               then the lists in wordID order, each exactly as in inverted.bin:
//                 [wordID] [numDocs], then numDocs times: [docID] [numHits] [hit] ...
//   baseDocs  = number of cases built by build_index (the first added docID)
//   baseWords = number of words in the barrels (the first new wordID)
// ---------------------------------------------------------------
#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "forward_index.h"
#include "inverted_index.h"

static const uint32_t ADDED_MAGIC = 0x42444441;   // the letters "ADDB"

// Path of the added barrel in folder `dir`, i.e. "<dir>/added.bin".
std::string addedBarrelPath(const std::string& dir);

class AddedBarrel {
public:
    // Start an empty added barrel for an index of `baseDocs` cases and
    // `baseWords` words (as built by build_index).
    void reset(uint32_t baseDocs, uint32_t baseWords);

    // Load <dir>/added.bin for an index whose document index holds `totalDocs`
    // cases (built + added) and whose barrels hold `baseWords` words. If there
    // is no such file, nothing was added: the barrel is empty
    // (reset(totalDocs, baseWords)) and true is returned. Returns false (and a
    // message in `error`) if the file is broken or was made for another index
    // (its baseWords differ, or its baseDocs + added cases != totalDocs).
    bool load(const std::string& dir, uint32_t totalDocs, uint32_t baseWords, std::string& error);

    // Write the barrel to <dir>/added.bin (through added.bin.tmp).
    bool save(const std::string& dir, std::string& error) const;

    // Write the barrel to exactly `path` (no renaming; save() uses it, and
    // SearchEngine::addCases writes all its files first and renames them last).
    bool write(const std::string& path, std::string& error) const;

    // Add the forward record of one new case. Its docID must be the next one
    // (baseDocs + numDocs()), so every list stays sorted by docID.
    bool add(const ForwardDoc& record);

    // The added cases' list of one word, or nullptr if no added case has it.
    const PostingList* find(uint32_t wordID) const;

    uint32_t baseDocs() const { return baseDocs_; }
    uint32_t baseWords() const { return baseWords_; }
    uint32_t numDocs() const { return numDocs_; }               // added cases
    size_t numLists() const { return lists_.size(); }           // words with an added list

private:
    uint32_t baseDocs_ = 0, baseWords_ = 0, numDocs_ = 0;
    std::map<uint32_t, PostingList> lists_;   // wordID -> its list (kept in wordID order)
};
