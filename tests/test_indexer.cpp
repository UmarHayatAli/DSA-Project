// ---------------------------------------------------------------
// test_indexer.cpp
//
// Unit tests for indexer.h: tokenizeCase() and indexCase(), also on a
// lexicon and document index that were saved and loaded again (that is
// what adding new cases to a finished index does).
//
// Run: build/test_indexer     (must end with "0 failed")
// ---------------------------------------------------------------

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "indexer.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

static int passed = 0;
static int failed = 0;

static void check(const std::string& testName, bool ok) {
    (ok ? passed : failed)++;
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << testName << "\n";
}

static json makeCase(uint64_t capId, const std::string& name, const std::string& head,
                     const std::vector<std::string>& opinions) {
    json ops = json::array();
    for (const std::string& o : opinions) ops.push_back({{"text", o}});
    return {{"id", capId},
            {"name", name},
            {"name_abbreviation", name},
            {"decision_date", "1990-05-01"},
            {"court", {{"name", "Arkansas Supreme Court"}}},
            {"casebody", {{"head_matter", head}, {"opinions", ops}}}};
}

static uint32_t idOf(const Lexicon& lex, const std::string& word) {
    uint32_t id = UINT32_MAX;
    lex.lookup(word, id);
    return id;
}

int main() {
    std::cout << "test_indexer\n";

    // ----- tokenizeCase -----
    {
        std::vector<Token> tokens;
        size_t title = tokenizeCase(makeCase(1, "Smith v. Jones", "Appeal from Pulaski",
                                             {"Affirmed in part", "Dissent here"}),
                                    tokens);
        std::vector<std::string> words;
        for (const Token& t : tokens) words.push_back(t.word);
        check("tokenizeCase: name, head matter, then every opinion, in order",
              words == std::vector<std::string>({"smith", "v", "jones", "appeal", "from",
                                                 "pulaski", "affirmed", "in", "part",
                                                 "dissent", "here"}));
        check("tokenizeCase: the name gives the title tokens", title == 3);
        bool positions = true;
        for (size_t i = 0; i < tokens.size(); i++) positions = positions && tokens[i].position == i;
        check("tokenizeCase: positions continue across the fields", positions);

        title = tokenizeCase(json{{"name", "Only A Name"}}, tokens);
        check("tokenizeCase: a case without casebody has only its name", title == 3 && tokens.size() == 3);
        title = tokenizeCase(json::object(), tokens);
        check("tokenizeCase: an empty case gives no tokens", title == 0 && tokens.empty());
    }

    // ----- indexCase on a new index -----
    DocIndex docs;
    Lexicon lex;
    std::vector<Token> tokens;
    std::vector<uint32_t> wordIDs;
    ForwardDoc record;
    uint32_t d0 = indexCase(makeCase(10, "Smith v. Jones", "", {"the contract was breached"}), 0,
                            50, docs, lex, tokens, wordIDs, record);
    uint32_t d1 = indexCase(makeCase(11, "Brown v. State", "", {"the theft of the horse"}), 51,
                            40, docs, lex, tokens, wordIDs, record);
    check("indexCase: docIDs 0, 1 and document index entries", d0 == 0 && d1 == 1 &&
          docs.size() == 2 && docs.get(1).capId == 11 && docs.get(1).offset == 51 &&
          docs.get(1).length == 40);
    check("indexCase: the forward record belongs to the case",
          record.docID == 1 && record.numTokens == tokens.size() && tokens.size() == 8);
    check("indexCase: wordIDs match the lexicon",
          wordIDs.size() == tokens.size() && lex.get(wordIDs[0]).word == "brown");
    check("indexCase: df counts cases, cf counts words",
          lex.get(idOf(lex, "the")).df == 2 && lex.get(idOf(lex, "the")).cf == 3 &&
              lex.get(idOf(lex, "theft")).df == 1);
    bool titleHit = false;
    for (const ForwardEntry& e : record.words) {
        if (e.wordID == idOf(lex, "brown")) titleHit = hitInTitle(e.hits[0]);
    }
    check("indexCase: a word of the name is a title hit", titleHit);

    // ----- save, load, and keep indexing (= adding cases to a finished index) -----
    const std::string dir = "test_indexer_tmp";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const size_t wordsBefore = lex.size();
    const uint32_t theDfBefore = lex.get(idOf(lex, "the")).df;
    check("save the lexicon and the document index",
          lex.saveBinary(dir + "/lexicon.bin") && docs.saveBinary(dir + "/docindex.bin"));

    Lexicon lex2;
    DocIndex docs2;
    check("load them again", lex2.loadBinary(dir + "/lexicon.bin") &&
                                 docs2.loadBinary(dir + "/docindex.bin") &&
                                 lex2.size() == wordsBefore && docs2.size() == 2);
    uint32_t d2 = indexCase(makeCase(12, "Green v. Hall", "", {"the negligence of the horse owner"}),
                            0, 60, docs2, lex2, tokens, wordIDs, record);
    check("after loading: the new case gets the next docID", d2 == 2 && docs2.size() == 3 &&
          docs2.get(2).capId == 12 && docs2.get(0).capId == 10);
    check("after loading: known words keep their wordID",
          idOf(lex2, "the") == idOf(lex, "the") && idOf(lex2, "horse") == idOf(lex, "horse"));
    check("after loading: known words count the new case once (df) and every use (cf)",
          lex2.get(idOf(lex2, "the")).df == theDfBefore + 1 &&
              lex2.get(idOf(lex2, "horse")).df == 2 && lex2.get(idOf(lex2, "horse")).cf == 2);
    uint32_t neg = idOf(lex2, "negligence");
    check("after loading: new words get the next wordIDs",
          neg >= wordsBefore && neg < lex2.size() && lex2.get(neg).df == 1 &&
              idOf(lex2, "green") == wordsBefore);

    // ----- caseFromText (plain-text cases for add_cases) -----
    {
        json c = caseFromText("\n  Doe v. Roe  \r\nDate: 2024-06-30\r\ncourt: Arkansas Court of Appeals\r\n"
                              "The appellant was negligent.\r\nReversed.\r\n");
        check("caseFromText: first non-empty line is the title",
              c.value("name", "") == "Doe v. Roe" && c.value("name_abbreviation", "") == "Doe v. Roe");
        check("caseFromText: Date: and Court: lines (any capitals)",
              c.value("decision_date", "") == "2024-06-30" &&
                  c["court"].value("name", "") == "Arkansas Court of Appeals");
        check("caseFromText: the rest is the opinion text",
              c["casebody"]["opinions"][0].value("text", "") ==
                  "The appellant was negligent.\r\nReversed.");
        check("caseFromText: no CAP id", !c.contains("id"));

        DocIndex d;
        Lexicon l;
        indexCase(c, 0, 0, d, l, tokens, wordIDs, record);
        check("caseFromText: the case can be indexed (title, date, court, words)",
              d.get(0).title == "Doe v. Roe" && d.get(0).date == 20240630 &&
                  d.get(0).court == COURT_APPEALS && idOf(l, "negligent") != UINT32_MAX &&
                  idOf(l, "date") == UINT32_MAX);

        json plain = caseFromText("Only a title\nand one line of text");
        check("caseFromText: without Date:/Court: lines",
              plain.value("name", "") == "Only a title" && !plain.contains("decision_date") &&
                  plain["casebody"]["opinions"][0].value("text", "") == "and one line of text");
        check("caseFromText: empty or blank text gives an empty object",
              caseFromText("").empty() && caseFromText(" \n\r\n\t").empty());
        check("caseFromText: a very long first line is cut",
              caseFromText(std::string(500, 'x') + "\nbody").value("name", "").size() == MAX_TEXT_TITLE);
    }

    fs::remove_all(dir);
    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
