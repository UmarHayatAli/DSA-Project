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
// ---------------------------------------------------------------
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "lexicon.h"

class Trie {
public:
    // Build the trie of every word in `lexicon`. The lexicon must stay alive
    // (and unchanged) as long as the trie is used: the trie keeps a pointer
    // to it to read the words and their counts.
    void build(const Lexicon& lexicon);

    // True if `word` is a whole word of the lexicon (not only a prefix).
    bool contains(const std::string& word) const;

    size_t nodeCount() const { return nodes_.size(); }
    size_t wordCount() const { return words_; }

    // Bytes used by the trie (nodes and lists), without the lexicon itself.
    size_t memoryBytes() const;

private:
    static const uint32_t NONE = UINT32_MAX;

    struct Node {
        uint32_t firstChild = NONE;    // index of the first child, NONE = leaf
        uint32_t nextSibling = NONE;   // index of the next child of the same parent
        uint32_t wordID = NONE;        // the word that ends here, NONE = only a prefix
        char letter = 0;               // the letter of this node (root: 0)
    };

    // Index of the node reached by spelling `prefix` from the root, or NONE.
    uint32_t findNode(const std::string& prefix) const;

    std::vector<Node> nodes_;              // nodes_[0] is the root
    const Lexicon* lexicon_ = nullptr;
    size_t words_ = 0;
};
