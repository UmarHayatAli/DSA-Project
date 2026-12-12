// ---------------------------------------------------------------
// trie.h
//
// TRIE (prefix tree) of every word in the lexicon, for AUTOCOMPLETE.
// Each node stands for one letter; the path from the root to a node spells
// a prefix, and a node where a word ends stores that word's wordID:
//
//   root
//    └ n
//       └ e
//          ├ g ─ l ─ i ─ g ─ e ─ n ─ c ─ e     "negligence" ends here
//          │                    └ t           "negligent" ends here
//          └ w                                "new" ends here
//
// Small nodes: 221,742 words give about a million nodes, so all nodes are in
// ONE std::vector and point to each other by index (4 bytes, not 8-byte
// pointers). A node does not keep a list of children: it keeps its FIRST
// child and its NEXT sibling, so all children of a node form a short linked
// list (at most 36 of them: a-z and 0-9, the only characters the tokenizer
// keeps). Finding a child walks that list.
//
// Building: the words are sorted alphabetically first. Then every new word
// shares its prefix with the word before it, so the child we need is always
// either the LAST child added to the node or a new one. Each word is
// inserted in O(length), and the nodes come out in depth-first order (a
// child always has a higher index than its parent).
//
// SUGGESTIONS: suggest(prefix, k) = up to k words that start with `prefix`,
// the most frequent first: highest df (number of cases), then highest cf,
// then alphabetical. To make it fast, every node keeps its TRIE_TOP_K best
// words, computed ONCE after building: the nodes are visited from the last
// to the first (so every child before its parent), and a node's best words
// are the best of its own word and its children's best words. A suggestion
// then only spells the prefix (O(prefix length x 36)) and copies the list
// of that node; it never looks at the thousands of words below it.
// Asking for more than TRIE_TOP_K words walks the whole subtree instead.
// ---------------------------------------------------------------
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "lexicon.h"

// How many best words every node keeps (= suggestions without walking the subtree).
const size_t TRIE_TOP_K = 10;

// One autocomplete suggestion.
struct Suggestion {
    std::string word;
    uint32_t wordID = 0;
    uint32_t df = 0;    // number of cases that contain the word
};

class Trie {
public:
    // Build the trie of every word in `lexicon`. The lexicon must stay alive
    // (and unchanged) as long as the trie is used: the trie keeps a pointer
    // to it to read the words and their counts.
    void build(const Lexicon& lexicon);

    // True if `word` is a whole word of the lexicon (not only a prefix).
    bool contains(const std::string& word) const;

    // Up to `k` lexicon words that start with `prefix`, the most frequent
    // first (see above). Capital letters in the prefix are made lowercase,
    // like the tokenizer does. The prefix itself is included if it is a word.
    // An empty prefix gives the most frequent words of all.
    std::vector<Suggestion> suggest(const std::string& prefix, size_t k = TRIE_TOP_K) const;

    size_t nodeCount() const { return nodes_.size(); }
    size_t wordCount() const { return words_; }

    // Bytes used by the trie (nodes and lists), without the lexicon itself.
    size_t memoryBytes() const;

private:
    static constexpr uint32_t NONE = UINT32_MAX;

    struct Node {
        uint32_t firstChild = NONE;    // index of the first child, NONE = leaf
        uint32_t nextSibling = NONE;   // index of the next child of the same parent
        uint32_t wordID = NONE;        // the word that ends here, NONE = only a prefix
        uint32_t topStart = 0;         // its best words are top_[topStart ...
        uint8_t topCount = 0;          //   ... topStart + topCount - 1], best first
        char letter = 0;               // the letter of this node (root: 0)
    };

    // True if word a must be suggested before word b.
    bool better(uint32_t a, uint32_t b) const;
    // Fill topStart / topCount of every node (called at the end of build).
    void computeTopWords();

    // Index of the node reached by spelling `prefix` from the root, or NONE.
    uint32_t findNode(const std::string& prefix) const;

    std::vector<Node> nodes_;              // nodes_[0] is the root
    std::vector<uint32_t> top_;            // the best-words lists of all nodes, one after another
    const Lexicon* lexicon_ = nullptr;
    size_t words_ = 0;
};
