// ---------------------------------------------------------------
// trie.cpp
//
// Builds the TRIE of all lexicon words (see trie.h).
// ---------------------------------------------------------------

#include "trie.h"

#include <algorithm>

void Trie::build(const Lexicon& lexicon) {
    lexicon_ = &lexicon;
    words_ = lexicon.size();
    nodes_.clear();
    nodes_.push_back(Node());   // the root

    // wordIDs sorted by their word, alphabetically.
    std::vector<uint32_t> order(lexicon.size());
    for (uint32_t id = 0; id < order.size(); id++) order[id] = id;
    std::sort(order.begin(), order.end(), [&lexicon](uint32_t a, uint32_t b) {
        return lexicon.get(a).word < lexicon.get(b).word;
    });

    // lastChild[n] = the child added last to node n (only needed while building).
    std::vector<uint32_t> lastChild(1, NONE);
    for (uint32_t id : order) {
        uint32_t node = 0;
        for (char c : lexicon.get(id).word) {
            uint32_t child = lastChild[node];
            if (child == NONE || nodes_[child].letter != c) {
                // Words come in sorted order, so a missing child is always a
                // new last child: link it after the old last one.
                Node fresh;
                fresh.letter = c;
                uint32_t index = static_cast<uint32_t>(nodes_.size());
                nodes_.push_back(fresh);
                lastChild.push_back(NONE);
                if (child == NONE) nodes_[node].firstChild = index;
                else nodes_[child].nextSibling = index;
                lastChild[node] = index;
                child = index;
            }
            node = child;
        }
        nodes_[node].wordID = id;
    }
    nodes_.shrink_to_fit();
}

uint32_t Trie::findNode(const std::string& prefix) const {
    if (nodes_.empty()) return NONE;
    uint32_t node = 0;
    for (char c : prefix) {
        uint32_t child = nodes_[node].firstChild;
        while (child != NONE && nodes_[child].letter != c) child = nodes_[child].nextSibling;
        if (child == NONE) return NONE;
        node = child;
    }
    return node;
}

bool Trie::contains(const std::string& word) const {
    uint32_t node = findNode(word);
    return node != NONE && nodes_[node].wordID != NONE;
}

size_t Trie::memoryBytes() const {
    return nodes_.capacity() * sizeof(Node);
}
