// ---------------------------------------------------------------
// test_trie.cpp
//
// Unit tests for the trie used by autocomplete: every lexicon word is found,
// prefixes that are not whole words are not, and shared prefixes share nodes.
// ---------------------------------------------------------------

#include <iostream>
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

    // ----- empty lexicon -----
    {
        Lexicon lex;
        Trie trie;
        trie.build(lex);
        check("empty lexicon: only the root, nothing found",
              trie.nodeCount() == 1 && !trie.contains("") && !trie.contains("a"));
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
