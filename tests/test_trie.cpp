// ---------------------------------------------------------------
// test_trie.cpp
//
// Unit tests for the trie used by autocomplete: every lexicon word is found,
// prefixes that are not whole words are not, shared prefixes share nodes, and
// suggestions come in the right order. On a generated lexicon of 3,000 words,
// suggest() is compared with a brute-force answer for every prefix.
// ---------------------------------------------------------------

#include <algorithm>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "lexicon.h"
#include "trie.h"

static int passed = 0;
static int failed = 0;

static void check(const std::string& testName, bool ok) {
    (ok ? passed : failed)++;
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << testName << "\n";
}

// Add `word` to the lexicon in `count` different cases (so df = count).
static void addWord(Lexicon& lex, const std::string& word, uint32_t count, uint32_t& nextDoc) {
    for (uint32_t i = 0; i < count; i++) lex.addOccurrence(word, nextDoc++);
}

static std::vector<std::string> words(const std::vector<Suggestion>& list) {
    std::vector<std::string> out;
    for (const Suggestion& s : list) out.push_back(s.word);
    return out;
}

// The right answer, found the slow way: look at every word of the lexicon.
static std::vector<std::string> bruteForce(const Lexicon& lex, const std::string& prefix, size_t k) {
    std::vector<uint32_t> ids;
    for (uint32_t id = 0; id < lex.size(); id++) {
        if (lex.get(id).word.compare(0, prefix.size(), prefix) == 0) ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end(), [&lex](uint32_t a, uint32_t b) {
        const WordInfo& x = lex.get(a);
        const WordInfo& y = lex.get(b);
        if (x.df != y.df) return x.df > y.df;
        if (x.cf != y.cf) return x.cf > y.cf;
        return x.word < y.word;
    });
    std::vector<std::string> out;
    for (size_t i = 0; i < ids.size() && i < k; i++) out.push_back(lex.get(ids[i]).word);
    return out;
}

int main() {
    std::cout << "Trie unit tests\n";

    // ----- structure -----
    {
        Lexicon lex;
        uint32_t doc = 0;
        // Not in alphabetical order on purpose: the trie sorts them itself.
        for (const char* w : {"new", "negligent", "negligence", "ne", "court", "1968", "a"}) {
            addWord(lex, w, 1, doc);
        }
        Trie trie;
        trie.build(lex);

        bool all = true;
        for (uint32_t id = 0; id < lex.size(); id++) all &= trie.contains(lex.get(id).word);
        check("every lexicon word is found", all && trie.wordCount() == lex.size());
        check("a word that is also a prefix of others is found (\"ne\")", trie.contains("ne"));
        check("a prefix that is not a word is not found",
              !trie.contains("negli") && !trie.contains("n") && !trie.contains("cour"));
        check("a word longer than every lexicon word is not found",
              !trie.contains("negligences") && !trie.contains("newer"));
        check("an unknown word is not found", !trie.contains("zebra") && !trie.contains("b"));
        check("the empty string is not a word", !trie.contains(""));
        check("numbers are words too", trie.contains("1968") && !trie.contains("196"));
        check("lookup is case-sensitive (the lexicon is lowercase)", !trie.contains("Court"));

        // Nodes: root + n,e (shared) + w + g,l,i,g,e,n (shared) + c,e + t
        //        + c,o,u,r,t + 1,9,6,8 + a  = 1 + 2 + 1 + 6 + 2 + 1 + 5 + 4 + 1 = 23
        check("shared prefixes share nodes (23 nodes)", trie.nodeCount() == 23);
        check("memory is counted", trie.memoryBytes() >= trie.nodeCount() * 13);
    }

    // ----- suggestions: most frequent first -----
    {
        Lexicon lex;
        uint32_t doc = 0;
        addWord(lex, "negligence", 50, doc);
        addWord(lex, "negligent", 30, doc);
        addWord(lex, "negligently", 5, doc);
        addWord(lex, "negotiate", 30, doc);
        addWord(lex, "ne", 2, doc);
        addWord(lex, "new", 80, doc);
        addWord(lex, "court", 100, doc);
        lex.addOccurrence("negotiate", doc - 1);   // one more time in the same case: cf 31, df 30
        Trie trie;
        trie.build(lex);

        check("most frequent first (df)",
              words(trie.suggest("negl")) ==
                  std::vector<std::string>({"negligence", "negligent", "negligently"}));
        check("same df: higher cf first",
              words(trie.suggest("neg", 3)) ==
                  std::vector<std::string>({"negligence", "negotiate", "negligent"}));
        check("k limits the number of suggestions",
              words(trie.suggest("ne", 2)) == std::vector<std::string>({"new", "negligence"}));
        check("the prefix itself is suggested if it is a word",
              words(trie.suggest("ne")).back() == "ne" && trie.suggest("ne").size() == 6);
        check("a whole word as prefix", words(trie.suggest("negligent")) ==
                                            std::vector<std::string>({"negligent", "negligently"}));
        check("capitals in the prefix do not matter",
              words(trie.suggest("NeGL")) == words(trie.suggest("negl")));
        check("empty prefix: the most frequent words of all",
              words(trie.suggest("", 2)) == std::vector<std::string>({"court", "new"}));
        check("no word with the prefix: no suggestion",
              trie.suggest("x").empty() && trie.suggest("negligences").empty() &&
                  trie.suggest("neg lig").empty());
        check("k = 0: no suggestion", trie.suggest("ne", 0).empty());
        std::vector<Suggestion> one = trie.suggest("negligence");
        check("a suggestion carries its wordID and df",
              one.size() == 1 && one[0].df == 50 && lex.get(one[0].wordID).word == "negligence");
    }

    // ----- suggestions equal the brute-force answer for every prefix -----
    {
        // 3,000 made-up words over a small alphabet (many shared prefixes),
        // each in a pseudo-random number of cases.
        Lexicon lex;
        uint32_t doc = 0, seed = 12345;
        auto next = [&seed]() { seed = seed * 1103515245u + 12345u; return (seed >> 16) & 0x7FFF; };
        std::set<std::string> made;
        while (made.size() < 3000) {
            std::string w;
            size_t len = 1 + next() % 7;
            for (size_t i = 0; i < len; i++) w += "abcde1"[next() % 6];
            if (made.insert(w).second) addWord(lex, w, 1 + next() % 40, doc);
        }
        Trie trie;
        trie.build(lex);

        std::set<std::string> prefixes = {""};
        for (const std::string& w : made) {
            for (size_t n = 1; n <= w.size(); n++) prefixes.insert(w.substr(0, n));
        }
        size_t wrong = 0, compared = 0;
        for (const std::string& p : prefixes) {
            for (size_t k : {1, 3, 10, 11, 50, 5000}) {   // 11 and more: walks the subtree
                compared++;
                if (words(trie.suggest(p, k)) != bruteForce(lex, p, k)) wrong++;
            }
        }
        std::cout << "        (" << compared << " prefix / k pairs compared, "
                  << trie.nodeCount() << " nodes)\n";
        check("3,000 words: every prefix, k = 1 ... 5000, equals brute force", wrong == 0);
        check("3,000 words: every word is found", [&]() {
            for (const std::string& w : made) if (!trie.contains(w)) return false;
            return true;
        }());
    }

    // ----- empty lexicon -----
    {
        Lexicon lex;
        Trie trie;
        trie.build(lex);
        check("empty lexicon: only the root, nothing found",
              trie.nodeCount() == 1 && !trie.contains("") && !trie.contains("a") &&
                  trie.suggest("").empty() && trie.suggest("a").empty());
    }

    // ----- building twice gives a fresh trie -----
    {
        Lexicon first, second;
        uint32_t doc = 0;
        addWord(first, "appeal", 1, doc);
        addWord(second, "order", 1, doc);
        Trie trie;
        trie.build(first);
        trie.build(second);
        check("building again replaces the old words",
              trie.contains("order") && !trie.contains("appeal") && trie.nodeCount() == 6);
    }

    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
