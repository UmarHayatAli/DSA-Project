// ---------------------------------------------------------------
// test_added.cpp
//
// Unit tests for the added barrel (added.h): adding records, finding lists,
// saving and loading, and refusing broken or foreign files.
//
// Run: build/test_added     (must end with "0 failed")
// ---------------------------------------------------------------

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "added.h"
#include "binary_io.h"

namespace fs = std::filesystem;

static int passed = 0;
static int failed = 0;

static void check(const std::string& testName, bool ok) {
    (ok ? passed : failed)++;
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << testName << "\n";
}

// A forward record: words[i] = (wordID, hit positions).
static ForwardDoc record(uint32_t docID,
                         const std::vector<std::pair<uint32_t, std::vector<uint32_t>>>& words) {
    ForwardDoc doc;
    doc.docID = docID;
    for (const auto& w : words) {
        ForwardEntry e;
        e.wordID = w.first;
        for (uint32_t pos : w.second) e.hits.push_back(pos << 2);
        doc.numTokens += static_cast<uint32_t>(w.second.size());
        doc.words.push_back(e);
    }
    return doc;
}

static bool sameList(const PostingList* a, const PostingList* b) {
    if (!a || !b || a->wordID != b->wordID || a->docs.size() != b->docs.size()) return false;
    for (size_t i = 0; i < a->docs.size(); i++) {
        if (a->docs[i].docID != b->docs[i].docID || a->docs[i].hits != b->docs[i].hits) return false;
    }
    return true;
}

int main() {
    std::cout << "test_added\n";
    const std::string dir = "test_added_tmp";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;

    // An index of 100 cases and 500 words; added cases start at docID 100.
    AddedBarrel added;
    added.reset(100, 500);
    check("a new added barrel is empty",
          added.numDocs() == 0 && added.numLists() == 0 && added.find(3) == nullptr);
    check("a record with the wrong docID is refused", !added.add(record(101, {{3, {0}}})) &&
                                                          !added.add(record(99, {{3, {0}}})));
    check("records with the next docIDs are added",
          added.add(record(100, {{3, {0, 4}}, {500, {1}}})) &&
              added.add(record(101, {{3, {2}}, {7, {0, 1}}})) && added.numDocs() == 2);
    const PostingList* three = added.find(3);
    check("a word in two added cases has both, in docID order",
          three && three->wordID == 3 && three->docs.size() == 2 && three->docs[0].docID == 100 &&
              three->docs[1].docID == 101 &&
              three->docs[0].hits == std::vector<uint32_t>({0u << 2, 4u << 2}));
    check("a new word (wordID >= baseWords) has its own list",
          added.find(500) && added.find(500)->docs.size() == 1 && added.numLists() == 3);
    check("a word in no added case has no list", added.find(8) == nullptr);

    // ----- save and load -----
    check("no added.bin: loading gives an empty barrel",
          added.load(dir, 100, 500, error) == true && added.numDocs() == 0);
    added.add(record(100, {{3, {0, 4}}, {500, {1}}}));
    added.add(record(101, {{3, {2}}, {7, {0, 1}}}));
    check("save", added.save(dir, error) && fs::exists(dir + "/added.bin") &&
                      !fs::exists(dir + "/added.bin.tmp"));
    AddedBarrel loaded;
    check("load gives the same lists", loaded.load(dir, 102, 500, error) &&
                                           loaded.numDocs() == 2 && loaded.numLists() == 3 &&
                                           sameList(loaded.find(3), added.find(3)) &&
                                           sameList(loaded.find(7), added.find(7)) &&
                                           sameList(loaded.find(500), added.find(500)));
    check("after loading, more cases can be added",
          loaded.add(record(102, {{7, {0}}})) && loaded.find(7)->docs.size() == 2);
    check("saving again replaces added.bin",
          loaded.save(dir, error) && added.load(dir, 103, 500, error) && added.numDocs() == 3 &&
              added.find(7)->docs.back().docID == 102);

    // ----- refused files -----
    check("an added.bin made for another index is refused (other case or word count)",
          !loaded.load(dir, 104, 500, error) && !error.empty() &&
              !loaded.load(dir, 103, 499, error));
    {
        std::ofstream out(dir + "/added.bin", std::ios::binary);
        writeU32(out, 0x12345678);
    }
    check("a file that is not an added barrel is refused", !loaded.load(dir, 100, 500, error));
    {
        std::ofstream out(dir + "/added.bin", std::ios::binary);
        writeU32(out, ADDED_MAGIC);
        writeU32(out, 100);
        writeU32(out, 500);
        writeU32(out, 1);      // 1 added case (docID 100)
        writeU32(out, 1);      // 1 list
        writeU32(out, 3);      // word 3
        writeU32(out, 1);      // in 1 case
        writeU32(out, 55);     // docID 55: a built case, not an added one
        writeU32(out, 1);
        writeU32(out, 0);
    }
    check("a list with a docID that is not an added case is refused",
          !loaded.load(dir, 101, 500, error) && loaded.numDocs() == 0);
    {
        std::ofstream out(dir + "/added.bin", std::ios::binary);
        writeU32(out, ADDED_MAGIC);
        writeU32(out, 100);
        writeU32(out, 500);
        writeU32(out, 1);
        writeU32(out, 2);      // says 2 lists, but the file ends
    }
    check("a cut-off file is refused", !loaded.load(dir, 101, 500, error));

    fs::remove_all(dir);
    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
