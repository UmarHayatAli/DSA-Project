// ---------------------------------------------------------------
// test_barrels.cpp
//
// Unit tests for the barrels: splitting a small inverted index into barrels
// with different target sizes, reading every word back through BarrelReader
// (it must give exactly the same list as InvertedIndexReader), the barrel
// ranges and sizes, removing old barrel files, and refusing broken files.
// ---------------------------------------------------------------

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "barrels.h"
#include "forward_index.h"
#include "inverted_index.h"
#include "lexicon.h"
#include "tokenizer.h"

namespace fs = std::filesystem;

static int passed = 0;
static int failed = 0;

static void check(const std::string& testName, bool ok) {
    (ok ? passed : failed)++;
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << testName << "\n";
}

// Tokenize a name + body like build_index does, look up wordIDs, build the ForwardDoc.
static ForwardDoc makeDoc(uint32_t docID, const std::string& name, const std::string& body,
                          Lexicon& lex) {
    std::vector<Token> tokens;
    uint32_t position = 0;
    tokenize(name, position, tokens);
    size_t titleTokens = tokens.size();
    tokenize(body, position, tokens);
    std::vector<uint32_t> wordIDs;
    for (const Token& t : tokens) wordIDs.push_back(lex.addOccurrence(t.word, docID));
    ForwardDoc doc;
    buildForwardDoc(docID, tokens, wordIDs, titleTokens, doc);
    return doc;
}

static bool sameList(const PostingList& a, const PostingList& b) {
    if (a.wordID != b.wordID || a.docs.size() != b.docs.size()) return false;
    for (size_t i = 0; i < a.docs.size(); i++) {
        if (a.docs[i].docID != b.docs[i].docID || a.docs[i].hits != b.docs[i].hits) return false;
    }
    return true;
}

// Every word read through the barrels equals the list in inverted.bin.
// Words are read from the last to the first, so the reader has to jump
// between barrel files.
static bool allListsMatch(BarrelReader& barrels, InvertedIndexReader& inverted) {
    if (barrels.size() != inverted.size()) return false;
    PostingList fromBarrel, fromInverted;
    for (uint32_t w = static_cast<uint32_t>(barrels.size()); w-- > 0;) {
        if (!barrels.read(w, fromBarrel) || !inverted.read(w, fromInverted) ||
            !sameList(fromBarrel, fromInverted)) {
            return false;
        }
    }
    return true;
}

// Barrel ranges cover 0 ... size-1 in order, with no gap or overlap, and
// barrelOf() agrees with the ranges.
static bool rangesCoverAllWords(const BarrelReader& r) {
    uint32_t expected = 0;
    for (uint32_t b = 0; b < r.numBarrels(); b++) {
        if (r.firstWord(b) != expected || r.lastWord(b) < r.firstWord(b)) return false;
        for (uint32_t w = r.firstWord(b); w <= r.lastWord(b); w++) {
            if (r.barrelOf(w) != b) return false;
        }
        expected = r.lastWord(b) + 1;
    }
    return expected == r.size();
}

// Number of barrel_*.bin files in a folder.
static size_t countBarrelFiles(const std::string& dir) {
    size_t n = 0;
    for (const auto& e : fs::directory_iterator(dir)) {
        if (e.path().filename().string().rfind("barrel_", 0) == 0) n++;
    }
    return n;
}

int main() {
    std::cout << "Barrels unit tests\n";

    // ----- a small inverted index with 4 cases (same cases as test_inverted_index) -----
    // wordIDs: smith 0, v 1, state 2, the 3, appealed 4, lost 5, jones 6, order 7,
    //          of 8, court 9, brown 10
    Lexicon lex;
    std::vector<ForwardDoc> docs;
    docs.push_back(makeDoc(0, "Smith v. State", "The state appealed. Smith lost. the state", lex));
    docs.push_back(makeDoc(1, "", "", lex));
    docs.push_back(makeDoc(2, "Jones v. Smith", "Jones appealed the order of the court.", lex));
    docs.push_back(makeDoc(3, "State v. Brown", "Brown appealed.", lex));

    const std::string dir = "test_barrels_tmp";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::string fwdBin = dir + "/forward.bin", fwdOff = dir + "/forward_off.bin";
    const std::string invBin = dir + "/inverted.bin", invOff = dir + "/inverted_off.bin";
    const uint32_t numWords = static_cast<uint32_t>(lex.size());

    bool ready = false;
    {
        ForwardIndexWriter writer;
        ready = writer.open(fwdBin);
        for (const ForwardDoc& d : docs) ready = ready && writer.add(d);
        ready = ready && writer.close(fwdOff);
        ForwardIndexReader forward;
        InvertedBuildStats invStats;
        std::string error;
        ready = ready && forward.open(fwdBin, fwdOff) &&
                buildInvertedIndex(forward, lex, invBin, invOff, 1 << 20, invStats, error);
    }
    check("write the forward and inverted index used by the tests", ready);

    check("barrelPath gives dir/barrel_NNN.bin", barrelPath("index", 7) == "index/barrel_007.bin");

    {   // inner block: readers close their files at the end, so they can be deleted (Windows)
    InvertedIndexReader inverted;
    bool invOpened = inverted.open(invBin, invOff);

    // ----- huge target: everything in one barrel -----
    BarrelBuildStats stats;
    std::string error;
    BarrelReader reader;
    bool built = buildBarrels(invBin, invOff, dir, 1 << 20, stats, error);
    bool opened = built && reader.open(dir);
    check("huge target gives one barrel", opened && stats.numBarrels == 1 && reader.numBarrels() == 1);
    check("one barrel: every list equals the inverted index",
          opened && invOpened && allListsMatch(reader, inverted));

    // ----- tiny target: one barrel per word -----
    built = buildBarrels(invBin, invOff, dir, 1, stats, error);
    opened = built && reader.open(dir);
    bool onePerWord = opened && reader.numBarrels() == numWords;
    for (uint32_t w = 0; onePerWord && w < numWords; w++) onePerWord = reader.barrelOf(w) == w;
    check("tiny target gives one barrel per word", onePerWord && stats.numBarrels == numWords);
    check("one barrel per word: every list equals the inverted index (jumping between files)",
          opened && invOpened && allListsMatch(reader, inverted));
    check("one barrel file is written per barrel", countBarrelFiles(dir) == numWords);

    // A barrel file that does not belong to the table (wrong header) is refused.
    reader.close();
    PostingList list;
    fs::copy_file(barrelPath(dir, 0), barrelPath(dir, 1), fs::copy_options::overwrite_existing);
    check("a barrel file with the wrong barrel number is refused", !reader.read(1, list));
    check("the other barrels still read fine", reader.read(0, list) && list.wordID == 0);

    // ----- medium target: some barrels hold several small words -----
    //   list size = 8 + 8 * df + 4 * cf bytes, e.g. "order" (1 case, 1 hit) = 20,
    //   "appealed" (3 cases, 3 hits) = 44. With a target of 41 bytes, "order" and
    //   "of" share a barrel (40 bytes), while "appealed" is alone.
    const uint64_t target = 41;
    built = buildBarrels(invBin, invOff, dir, target, stats, error);
    opened = built && reader.open(dir);
    check("medium target: every list equals the inverted index",
          opened && invOpened && allListsMatch(reader, inverted));
    check("barrels cover all wordIDs in order, with no gap or overlap",
          opened && rangesCoverAllWords(reader));

    bool someShared = false, bigAlone = true, smallFit = true, someBig = false;
    for (uint32_t b = 0; opened && b < reader.numBarrels(); b++) {
        uint64_t bytes = 0;
        for (uint32_t w = reader.firstWord(b); w <= reader.lastWord(b); w++) {
            uint64_t listBytes = postingListBytes(lex.get(w).df, lex.get(w).cf);
            bytes += listBytes;
            if (listBytes > target) {
                someBig = true;
                bigAlone &= reader.firstWord(b) == reader.lastWord(b);
            }
        }
        if (reader.lastWord(b) > reader.firstWord(b)) {
            someShared = true;
            smallFit &= bytes <= target;
        }
    }
    check("some barrels hold several words, and those stay within the target",
          someShared && smallFit);
    check("a word bigger than the target gets a barrel of its own", someBig && bigAlone);

    uint64_t barrelBytes = 0;
    for (uint32_t b = 0; b < stats.numBarrels; b++) {
        barrelBytes += fs::file_size(barrelPath(dir, b)) - BARREL_HEADER_BYTES;
    }
    uint64_t invListBytes = fs::file_size(invBin) - 8;
    check("barrel sizes (without headers) add up to inverted.bin (without its header)",
          barrelBytes == invListBytes && stats.totalListBytes == invListBytes);
    check("stats agree with the reader",
          opened && stats.numBarrels == reader.numBarrels() && stats.numWords == numWords &&
              stats.smallestBarrel <= stats.largestBarrel);

    // ----- rebuilding with fewer barrels removes the old barrel files -----
    reader.close();
    built = buildBarrels(invBin, invOff, dir, 1 << 20, stats, error);
    check("rebuilding removes old barrel files", built && countBarrelFiles(dir) == 1);

    // ----- errors -----
    opened = reader.open(dir);
    check("reading a wordID that does not exist fails", opened && !reader.read(numWords, list));

    BarrelReader missing;
    check("opening a folder without barrels.bin fails", !missing.open("no_such_folder"));

    std::string badError;
    BarrelBuildStats badStats;
    check("building from files that are not an inverted index is refused",
          !buildBarrels(fwdBin, fwdOff, dir, 1 << 20, badStats, badError) && !badError.empty());
    reader.close();
    }

    fs::remove_all(dir);

    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
