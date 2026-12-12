// ---------------------------------------------------------------
// test_search.cpp
//
// Unit tests for the search: builds a small index (document index, lexicon,
// forward and inverted index, barrels) from a few made-up cases, then checks
// which cases are found (all words must match) and how they are ranked.
// Each ranking rule is tested with two cases that differ only in that rule.
// ---------------------------------------------------------------

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "barrels.h"
#include "docindex.h"
#include "forward_index.h"
#include "inverted_index.h"
#include "json.hpp"
#include "lexicon.h"
#include "search.h"
#include "tokenizer.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

static int passed = 0;
static int failed = 0;

static void check(const std::string& testName, bool ok) {
    (ok ? passed : failed)++;
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << testName << "\n";
}

struct TestCase {
    std::string name, text;
    std::string date = "1950-01-01";
    std::string court = "Arkansas Supreme Court";
    double pagerank = 0.5;
};

// Build every index file from `cases` into `dir`, the same way build_index does.
static bool buildIndex(const std::vector<TestCase>& cases, const std::string& dir) {
    fs::remove_all(dir);
    fs::create_directories(dir);
    DocIndex docs;
    Lexicon lex;
    ForwardIndexWriter writer;
    if (!writer.open(dir + "/forward.bin")) return false;
    for (const TestCase& c : cases) {
        json j = {{"name", c.name},
                  {"name_abbreviation", c.name},
                  {"decision_date", c.date},
                  {"court", {{"name", c.court}}},
                  {"analysis", {{"pagerank", {{"percentile", c.pagerank}}}}},
                  {"casebody", {{"opinions", json::array({{{"text", c.text}}})}}}};
        uint32_t docID = docs.add(j, 0, 0);
        std::vector<Token> tokens;
        uint32_t position = 0;
        tokenize(c.name, position, tokens);
        size_t titleTokens = tokens.size();
        tokenize(c.text, position, tokens);
        std::vector<uint32_t> wordIDs;
        for (const Token& t : tokens) wordIDs.push_back(lex.addOccurrence(t.word, docID));
        ForwardDoc doc;
        buildForwardDoc(docID, tokens, wordIDs, titleTokens, doc);
        if (!writer.add(doc)) return false;
    }
    if (!writer.close(dir + "/forward_off.bin")) return false;
    if (!docs.saveBinary(dir + "/docindex.bin") || !lex.saveBinary(dir + "/lexicon.bin")) {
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

static std::set<uint32_t> idSet(const SearchResults& r) {
    std::vector<uint32_t> v = ids(r);
    return std::set<uint32_t>(v.begin(), v.end());
}

int main() {
    std::cout << "Search unit tests\n";

    // Each pair differs in one ranking rule only. The case that must win always
    // has the HIGHER docID, so a tie (broken by lower docID) makes the test fail.
    std::vector<TestCase> cases(12);
    //   title hit ("fraud"): case 1 has it once in the title, case 0 twice in the text
    cases[0] = {"Roe v. Doe", "fraud fraud alpha beta gamma"};
    cases[1] = {"Fraud v. Doe", "alpha beta gamma delta epsilon"};
    //   more hits ("theft")
    cases[2] = {"Cal v. Dan", "theft filler filler filler filler"};
    cases[3] = {"Ann v. Bob", "theft theft theft filler filler"};
    //   words close together ("breach contract")
    cases[4] = {"Gus v. Hal", "breach one two three four five six seven eight contract"};
    cases[5] = {"Eve v. Fay", "breach contract one two three four five six seven eight"};
    //   PageRank ("lease")
    cases[6] = {"Kim v. Lee", "lease and payment overdue"};
    cases[6].pagerank = 0.1;
    cases[7] = {"Ian v. Jo", "lease and payment overdue"};
    cases[7].pagerank = 0.9;
    //   court ("trespass")
    cases[8] = {"Ola v. Pat", "trespass on land"};
    cases[8].court = "Arkansas Court of Appeals";
    cases[9] = {"Mo v. Ned", "trespass on land"};
    //   date ("bailment")
    cases[10] = {"Sam v. Tom", "bailment of goods"};
    cases[10].date = "1850-05-01";
    cases[11] = {"Quin v. Ray", "bailment of goods"};
    cases[11].date = "1990-05-01";

    const std::string dir = "test_search_tmp";
    check("build the test index", buildIndex(cases, dir));

    {
    SearchEngine engine;
    std::string error;
    bool opened = engine.open(dir, error);
    check("open the index", opened && engine.docs().size() == cases.size());

    // ----- which cases are found -----
    SearchResults r = engine.search("payment");
    check("one word finds exactly the cases that contain it",
          r.totalMatches == 2 && idSet(r) == std::set<uint32_t>({6, 7}));

    r = engine.search("lease overdue");
    check("several words: cases that contain all of them",
          r.totalMatches == 2 && idSet(r) == std::set<uint32_t>({6, 7}));

    r = engine.search("lease theft");
    check("several words that are never in the same case: no result",
          r.totalMatches == 0 && r.top.empty());

    r = engine.search("fraud and");
    check("\"and\" must match too (fraud cases do not contain \"and\")", r.totalMatches == 0);

    r = engine.search("lease and payment");
    check("a query with \"and\" finds cases that contain \"and\"", r.totalMatches == 2);

    r = engine.search("zebra theft");
    check("a word in no case: no result, and the word is reported",
          r.totalMatches == 0 && r.unknownWords == std::vector<std::string>({"zebra"}));

    r = engine.search("  !!! ...  ");
    check("a query without words gives no result", r.words.empty() && r.totalMatches == 0);

    check("capitals and punctuation do not matter",
          ids(engine.search("THEFT!!")) == ids(engine.search("theft")));

    r = engine.search("theft theft");
    check("a repeated word counts once", r.words.size() == 1 && r.totalMatches == 2);

    r = engine.search("of");
    bool sorted = true;
    for (size_t i = 1; i < r.top.size(); i++) sorted &= r.top[i - 1].score >= r.top[i].score;
    check("results are sorted by score, best first", r.totalMatches == 2 && sorted);

    r = engine.search("theft", 1);
    check("maxResults limits the list, totalMatches still counts all",
          r.top.size() == 1 && r.totalMatches == 2);

    // ----- ranking: each pair differs in one thing only -----
    check("a hit in the title ranks higher", ids(engine.search("fraud")) == std::vector<uint32_t>({1, 0}));
    check("more hits rank higher", ids(engine.search("theft")) == std::vector<uint32_t>({3, 2}));
    check("words close together rank higher",
          ids(engine.search("breach contract")) == std::vector<uint32_t>({5, 4}));
    check("higher PageRank ranks higher", ids(engine.search("lease")) == std::vector<uint32_t>({7, 6}));
    check("Supreme Court ranks above Court of Appeals",
          ids(engine.search("trespass")) == std::vector<uint32_t>({9, 8}));
    check("a newer decision ranks higher", ids(engine.search("bailment")) == std::vector<uint32_t>({11, 10}));

    r = engine.search("fraud");
    check("scores are positive", !r.top.empty() && r.top.back().score > 0);

    // ----- autocomplete: finish the last word of the query -----
    using Strings = std::vector<std::string>;
    check("autocomplete: one word", engine.complete("tres") == Strings({"trespass"}));
    check("autocomplete: most frequent first (lease in 2 cases, lee in 1)",
          engine.complete("le") == Strings({"lease", "lee"}));
    check("autocomplete: only the last word is completed, the rest stays as typed",
          engine.complete("Breach con") == Strings({"Breach contract"}) &&
              engine.complete("lease and pay") == Strings({"lease and payment"}));
    check("autocomplete: capitals in the last word do not matter",
          engine.complete("TRES") == Strings({"trespass"}));
    check("autocomplete: k limits the suggestions", engine.complete("le", 1) == Strings({"lease"}));
    check("autocomplete: nothing after a space, punctuation or an empty query",
          engine.complete("lease ").empty() && engine.complete("lease,").empty() &&
              engine.complete("").empty());
    check("autocomplete: nothing for a prefix of no word", engine.complete("zebr").empty());
    check("autocomplete: the trie holds every lexicon word",
          engine.trie().wordCount() == engine.lexicon().size() && engine.trie().contains("bailment"));

    SearchEngine missing;
    std::string missingError;
    check("opening a folder without an index fails",
          !missing.open("no_such_folder", missingError) && !missingError.empty());
    }

    fs::remove_all(dir);
    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
