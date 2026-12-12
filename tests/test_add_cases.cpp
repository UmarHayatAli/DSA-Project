// ---------------------------------------------------------------
// test_add_cases.cpp
//
// Unit tests for adding cases to a finished index (SearchEngine::addCases):
// new cases can be searched at once, old results do not change, everything
// is still there after opening the index again, and bad input is skipped.
//
// Run: build/test_add_cases     (must end with "0 failed")
// ---------------------------------------------------------------

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "barrels.h"
#include "binary_io.h"
#include "indexer.h"
#include "inverted_index.h"
#include "search.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

static int passed = 0;
static int failed = 0;

static void check(const std::string& testName, bool ok) {
    (ok ? passed : failed)++;
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << testName << "\n";
}

static json makeCase(uint64_t capId, const std::string& name, const std::string& text,
                     const std::string& date = "1950-01-01") {
    return {{"id", capId},
            {"name", name},
            {"name_abbreviation", name},
            {"decision_date", date},
            {"court", {{"name", "Arkansas Supreme Court"}}},
            {"casebody", {{"opinions", json::array({{{"text", text}}})}}}};
}

// Build every index file from `cases` into `dir`, the same way build_index does.
static bool buildIndex(const std::vector<json>& cases, const std::string& dir) {
    fs::remove_all(dir);
    fs::create_directories(dir);
    DocIndex docs;
    Lexicon lex;
    ForwardIndexWriter writer;
    if (!writer.open(dir + "/forward.bin")) return false;
    std::vector<Token> tokens;
    std::vector<uint32_t> wordIDs;
    ForwardDoc record;
    for (const json& c : cases) {
        indexCase(c, 0, 0, docs, lex, tokens, wordIDs, record);
        if (!writer.add(record)) return false;
    }
    if (!writer.close(dir + "/forward_off.bin") || !docs.saveBinary(dir + "/docindex.bin") ||
        !lex.saveBinary(dir + "/lexicon.bin")) {
        return false;
    }
    std::string error;
    InvertedBuildStats invStats;
    BarrelBuildStats barrelStats;
    ForwardIndexReader forward;
    return forward.open(dir + "/forward.bin", dir + "/forward_off.bin") &&
           buildInvertedIndex(forward, lex, dir + "/inverted.bin", dir + "/inverted_off.bin",
                              1 << 20, invStats, error) &&
           buildBarrels(dir + "/inverted.bin", dir + "/inverted_off.bin", dir, 64, barrelStats,
                        error);
}

static std::vector<uint32_t> ids(const SearchResults& r) {
    std::vector<uint32_t> out;
    for (const SearchHit& h : r.top) out.push_back(h.docID);
    return out;
}

static uint32_t dfOf(const SearchEngine& e, const std::string& word) {
    uint32_t id = 0;
    return e.lexicon().lookup(word, id) ? e.lexicon().get(id).df : 0;
}

// All tests; the engines are closed when it returns (on Windows an open
// barrel file cannot be deleted).
static void runTests(const std::string& dir) {
    std::string error;

    const std::vector<json> built = {
        makeCase(1, "Smith v. Jones", "the buyer sued for breach of contract and damages"),
        makeCase(2, "State v. Brown", "the theft of a horse is a crime in this state"),
        makeCase(3, "Green v. Hall", "negligence of the driver caused the accident"),
        makeCase(4, "Lee v. Park", "the lease was ended for breach of the contract terms")};
    check("build the test index", buildIndex(built, dir));

    SearchEngine engine;
    check("open it", engine.open(dir, error) && engine.docs().size() == 4 &&
                         engine.addedCases() == 0);
    const std::vector<uint32_t> theftBefore = ids(engine.search("theft"));
    const std::vector<uint32_t> contractBefore = ids(engine.search("breach contract"));
    const uint32_t contractDf = dfOf(engine, "contract");
    const size_t wordsBefore = engine.lexicon().size();

    // Vectors for semantic search, made for the BUILT lexicon (like download_glove.py).
    {
        uint32_t horse = 0;
        engine.lexicon().lookup("horse", horse);
        std::ofstream out(dir + "/vectors.bin", std::ios::binary);
        writeU32(out, 0x53434556);
        writeU32(out, static_cast<uint32_t>(wordsBefore));
        writeU32(out, 2);
        writeU32(out, 1);
        writeU32(out, horse);
        writeF32(out, 1);
        writeF32(out, 0);
    }
    check("open again with vectors.bin", engine.open(dir, error) && engine.hasVectors());

    // ----- add cases -----
    AddResult r;
    const std::vector<json> batch1 = {
        makeCase(5, "Zebra v. Lion", "the zebra crossed the river in breach of contract", "2001-03-04"),
        makeCase(2, "State v. Brown", "a copy of a case that is already in the index"),
        json::object(),                          // no text
        json::array({1, 2}),                     // not a case
        makeCase(0, "Plain text note", "a note about zebra crossings")};
    check("addCases succeeds", engine.addCases(batch1, r, error));
    check("2 cases added, 3 skipped with a reason",
          r.added == 2 && r.skipped.size() == 3 && r.firstDocID == 4 &&
              r.skipped[0].find("already in the index") != std::string::npos &&
              r.skipped[1].find("no text") != std::string::npos &&
              r.skipped[2].find("not a JSON object") != std::string::npos);
    check("new docIDs continue after the built ones",
          engine.docs().size() == 6 && engine.docs().get(4).capId == 5 &&
              engine.docs().get(4).title == "Zebra v. Lion" && engine.isAdded(4) &&
              !engine.isAdded(3) && engine.addedCases() == 2);
    check("new words get new wordIDs",
          r.newWords > 0 && engine.lexicon().size() == wordsBefore + r.newWords &&
              dfOf(engine, "zebra") == 2);
    check("a new word can be searched at once",
          ids(engine.search("zebra")).size() == 2 && engine.search("zebra").totalMatches == 2);
    check("a known word finds old and new cases (df goes up)",
          dfOf(engine, "contract") == contractDf + 1 &&
              engine.search("breach contract").totalMatches == contractBefore.size() + 1);
    std::vector<uint32_t> contractAfter = ids(engine.search("breach contract", 50));
    std::sort(contractAfter.begin(), contractAfter.end());
    check("the joined list is in docID order, the new case last",
          !contractAfter.empty() && contractAfter.back() == 4);
    check("a query without new words gives the same result as before",
          ids(engine.search("theft")) == theftBefore);
    check("a word only in the new case and one only in an old case: no match",
          engine.search("zebra theft").totalMatches == 0);
    check("autocomplete knows the new word", engine.complete("zeb") == std::vector<std::string>({"zebra"}));
    check("semantic search still works after adding (vectors of the built words)",
          engine.hasVectors() && engine.search("horse", 10, true).totalMatches == 1);

    // ----- the files -----
    check("added.jsonl holds the added cases' lines", [&] {
        std::ifstream in(dir + "/added.jsonl", std::ios::binary);
        const DocInfo& d = engine.docs().get(5);
        std::string line(d.length, '\0');
        in.seekg(static_cast<std::streamoff>(d.offset));
        in.read(&line[0], d.length);
        json c = json::parse(line, nullptr, false);
        return !c.is_discarded() && c.value("name", "") == "Plain text note";
    }());
    check("no .tmp file is left", !fs::exists(dir + "/added.bin.tmp") &&
                                      !fs::exists(dir + "/lexicon.bin.tmp") &&
                                      !fs::exists(dir + "/docindex.bin.tmp"));
    check("the big barrels are not changed", engine.search("theft").totalMatches == 1);

    // ----- open again: everything is still there -----
    SearchEngine again;
    check("open the index again", again.open(dir, error) && again.docs().size() == 6 &&
                                      again.addedCases() == 2 && again.hasVectors());
    check("after opening again: the same results",
          ids(again.search("zebra")) == ids(engine.search("zebra")) &&
              ids(again.search("breach contract")) == ids(engine.search("breach contract")) &&
              ids(again.search("theft")) == theftBefore);

    // ----- a second batch -----
    check("add a second batch", again.addCases({makeCase(6, "Ox v. Cart", "the zebra and the ox")}, r, error) &&
                                    r.added == 1 && r.firstDocID == 6);
    check("the second batch continues the docIDs and lists",
          again.search("zebra").totalMatches == 3 && again.docs().get(6).capId == 6);
    check("a case added in an earlier run is a duplicate now",
          again.addCases({makeCase(5, "Zebra v. Lion", "again")}, r, error) && r.added == 0 &&
              r.skipped.size() == 1);
    check("nothing to add: true, nothing written", again.addCases({}, r, error) && r.added == 0);
    SearchEngine third;
    check("open after the second batch",
          third.open(dir, error) && third.docs().size() == 7 && third.search("zebra").totalMatches == 3);

    // ----- broken index -----
    fs::rename(dir + "/added.bin", dir + "/added.bak");
    SearchEngine broken;
    check("opening without added.bin (but with added cases) fails with a message",
          !broken.open(dir, error) && !error.empty());
    fs::rename(dir + "/added.bak", dir + "/added.bin");
    SearchEngine none;
    check("addCases without an open index fails", !none.addCases({makeCase(9, "A", "b")}, r, error));
}

int main() {
    std::cout << "test_add_cases\n";
    const std::string dir = "test_add_cases_tmp";
    runTests(dir);
    fs::remove_all(dir);
    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
