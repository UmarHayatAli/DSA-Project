// ---------------------------------------------------------------
// test_search.cpp
//
// Unit tests for the search: builds a small index (document index, lexicon,
// forward and inverted index, barrels) from a few made-up cases, then checks
// which cases are found (all words must match) and how they are ranked.
// Each ranking rule is tested with two cases that differ only in that rule.
// Semantic search is tested on a second small index with made-up word
// vectors (vectors.bin written here, like scripts/download_glove.py does).
// ---------------------------------------------------------------

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "barrels.h"
#include "binary_io.h"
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

// Write <dir>/vectors.bin with a vector for each of `words` (dimension 4),
// in the layout of scripts/download_glove.py. `lexiconSize` 0 = the real size.
static bool writeVectors(const std::string& dir,
                         const std::vector<std::pair<std::string, std::vector<float>>>& words,
                         uint32_t lexiconSize = 0) {
    Lexicon lex;
    if (!lex.loadBinary(dir + "/lexicon.bin")) return false;
    std::vector<std::pair<uint32_t, std::vector<float>>> rows;
    for (const auto& w : words) {
        uint32_t id = 0;
        if (!lex.lookup(w.first, id)) return false;
        rows.push_back({id, w.second});
    }
    std::sort(rows.begin(), rows.end());
    std::ofstream out(dir + "/vectors.bin", std::ios::binary);
    writeU32(out, 0x53434556);
    writeU32(out, lexiconSize ? lexiconSize : static_cast<uint32_t>(lex.size()));
    writeU32(out, 4);
    writeU32(out, static_cast<uint32_t>(rows.size()));
    for (const auto& r : rows) {
        writeU32(out, r.first);
        for (float x : r.second) writeF32(out, x);
    }
    return static_cast<bool>(out);
}

// A unit vector in the first two dimensions whose cosine with (1,0,0,0) is c.
static std::vector<float> atCosine(float c) { return {c, std::sqrt(1 - c * c), 0, 0}; }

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

    // Hot lists: the most common words' lists are kept in RAM; results must
    // be exactly the same as when every list is read from the barrels.
    {
        check("hot lists: open() keeps every list of this small index in RAM",
              engine.hotWords() == engine.lexicon().size() && engine.hotBytes() > 0);
        const std::vector<std::string> queries = {"fraud", "theft", "lease", "and", "breach lease",
                                                  "trespass and fraud", "zebra", "bailment"};
        std::vector<SearchResults> inRam;
        for (const std::string& q : queries) inRam.push_back(engine.search(q, 10));
        check("hot lists: a budget of 0 keeps none in RAM",
              engine.loadHotLists(0) && engine.hotWords() == 0 && engine.hotBytes() == 0);
        bool same = true;
        for (size_t i = 0; i < queries.size(); i++) {
            SearchResults fromDisk = engine.search(queries[i], 10);
            same = same && ids(fromDisk) == ids(inRam[i]) && fromDisk.totalMatches == inRam[i].totalMatches;
            for (size_t k = 0; same && k < fromDisk.top.size(); k++) {
                same = std::fabs(fromDisk.top[k].score - inRam[i].top[k].score) < 1e-9;
            }
        }
        check("hot lists: same cases, order and scores as reading from disk", same);
        engine.loadHotLists(1);
        check("hot lists: a budget too small for any list keeps none", engine.hotWords() == 0);
        check("hot lists: restored with the full budget",
              engine.loadHotLists(HOT_LIST_BYTES) && engine.hotWords() == engine.lexicon().size());
        check("hot lists: results unchanged after restoring",
              ids(engine.search("theft")) == ids(inRam[1]));
    }

    // suggestLastWord(): the words of complete() with their df (used by /api/suggest).
    {
        size_t start = 99;
        std::vector<Suggestion> s = engine.suggestLastWord("Breach LE", 10, start);
        check("suggest words: only the words, with their df, most frequent first",
              s.size() == 2 && s[0].word == "lease" && s[0].df == 2 && s[1].word == "lee" &&
                  s[1].df == 1 && start == 7);
        check("suggest words: a hyphen or comma also ends a word",
              engine.suggestLastWord("breach-tres", 10, start).size() == 1 && start == 7 &&
                  engine.suggestLastWord("contract,tres", 10, start).size() == 1 && start == 9);
        check("suggest words: same words and order as complete()",
              engine.suggestLastWord("le", 1, start).size() == 1 &&
                  engine.suggestLastWord("le", 1, start)[0].word == "lease");
        check("suggest words: nothing after a space, or an empty query",
              engine.suggestLastWord("lease ", 10, start).empty() && start == 6 &&
                  engine.suggestLastWord("", 10, start).empty() && start == 0);
    }

    SearchEngine missing;
    std::string missingError;
    check("opening a folder without an index fails",
          !missing.open("no_such_folder", missingError) && !missingError.empty());
    }

    fs::remove_all(dir);

    // ----- semantic search -----
    // "automobile" has 4 similar words (car 0.95, vehicle 0.9, truck 0.85,
    // auto 0.8); only the best SEMANTIC_EXTRA_WORDS = 3 are added. "found" has
    // the same vector as "automobile", but it is in 7 of 10 cases (over
    // SEMANTIC_MAX_DF_SHARE), so it is never added. "banana" is unrelated.
    // automobile, car, vehicle and truck are each in 2 cases (same idf), so
    // only the similarity decides their order. The case that must rank higher
    // always has the higher docID (a tie would fail the test).
    std::vector<TestCase> sem(10);
    sem[0] = {"Doe v. Roe", "the stolen auto was found"};
    sem[1] = {"Doe v. Roe", "the stolen banana was found"};
    sem[2] = {"Doe v. Roe", "the stolen truck was found"};
    sem[3] = {"Doe v. Roe", "the stolen vehicle was found"};
    sem[4] = {"Doe v. Roe", "the stolen car was found"};
    sem[5] = {"Doe v. Roe", "the stolen automobile was found"};
    sem[6] = {"Doe v. Roe", "the stolen automobile car vehicle truck were found"};
    sem[7] = {"Doe v. Roe", "a green pear"};
    sem[8] = {"Doe v. Roe", "a red apple"};
    sem[9] = {"Doe v. Roe", "a ripe plum"};
    const std::string semDir = "test_search_semantic_tmp";
    bool built = buildIndex(sem, semDir);
    {
        SearchEngine plain;
        std::string error;
        check("semantic: without vectors.bin the index opens, semantic search = normal search",
              built && plain.open(semDir, error) && !plain.hasVectors() &&
                  ids(plain.search("stolen automobile", 10, true)) ==
                      ids(plain.search("stolen automobile")) &&
                  !plain.search("stolen automobile", 10, true).semantic);
    }
    check("semantic: write the test vectors",
          writeVectors(semDir, {{"automobile", {1, 0, 0, 0}},
                                {"car", atCosine(0.95f)},
                                {"vehicle", atCosine(0.9f)},
                                {"truck", atCosine(0.85f)},
                                {"auto", atCosine(0.8f)},
                                {"found", {1, 0, 0, 0}},
                                {"banana", {0, 0, 0, 1}},
                                {"apple", {0, 0, 1, 0}},
                                {"pear", {0, 0, 0.9f, 0.3f}}}));   // apple 0.95, banana 0.32
    {
        SearchEngine engine;
        std::string error;
        check("semantic: open with vectors.bin", engine.open(semDir, error) && engine.hasVectors() &&
                                                     engine.vectors().size() == 9);

        SearchResults normal = engine.search("stolen automobile");
        check("semantic: off by default, only cases with the typed words",
              idSet(normal) == std::set<uint32_t>({5, 6}) && normal.addedWords.empty() &&
                  !normal.semantic);

        SearchResults r = engine.search("stolen automobile", 10, true);
        std::vector<std::string> added;
        for (const AddedWord& a : r.addedWords) added.push_back(a.word);
        check("semantic: the 3 most similar words are added, most similar first",
              r.semantic && added == std::vector<std::string>({"car", "vehicle", "truck"}));
        check("semantic: an added word knows its query word and similarity",
              r.addedWords.size() == 3 && r.addedWords[0].forWord == "automobile" &&
                  std::fabs(r.addedWords[0].similarity - 0.95f) < 1e-4);
        check("semantic: cases with a similar word are found too (not auto: 4th, not banana)",
              idSet(r) == std::set<uint32_t>({2, 3, 4, 5, 6}) && r.totalMatches == 5);
        check("semantic: typed word first, then by similarity (automobile > car > vehicle > truck)",
              ids(r) == std::vector<uint32_t>({6, 5, 4, 3, 2}));
        check("semantic: scores fall strictly with similarity (no ties)",
              r.top.size() == 5 && r.top[1].score > r.top[2].score && r.top[2].score > r.top[3].score);
        check("semantic: a very common word (\"found\", 7 of 10 cases) is never added",
              std::find(added.begin(), added.end(), "found") == added.end());
        check("semantic: a very common query word is not expanded",
              engine.search("found", 10, true).addedWords.empty());
        uint32_t bananaID = 0, foundID = 0;
        engine.lexicon().lookup("banana", bananaID);
        engine.lexicon().lookup("found", foundID);
        check("semantic: words below the similarity limit are not added",
              engine.similarTo(bananaID).empty() &&
                  idSet(engine.search("stolen banana", 10, true)) == std::set<uint32_t>({1}));
        check("semantic: similarTo() of a common word is empty", engine.similarTo(foundID).empty());
        SearchResults fruit = engine.search("apple", 10, true);
        check("semantic: one word, other similar words (apple + pear)",
              fruit.addedWords.size() == 1 && fruit.addedWords[0].word == "pear" &&
                  ids(fruit) == std::vector<uint32_t>({8, 7}));
        check("semantic: a word in no case still gives no result",
              engine.search("stolen zeppelin", 10, true).totalMatches == 0);
    }
    check("semantic: a vectors.bin made for another lexicon is refused", [&]() {
        writeVectors(semDir, {{"automobile", {1, 0, 0, 0}}}, 12345);
        SearchEngine other;
        std::string error;
        return !other.open(semDir, error) && !error.empty();
    }());
    fs::remove_all(semDir);

    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
