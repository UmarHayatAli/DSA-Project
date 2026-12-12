// ---------------------------------------------------------------
// trie.cpp
//
// Builds the TRIE of all lexicon words and gives autocomplete
// suggestions, the most frequent words first (see trie.h).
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
    computeTopWords();
}

bool Trie::better(uint32_t a, uint32_t b) const {
    const WordInfo& x = lexicon_->get(a);
    const WordInfo& y = lexicon_->get(b);
    if (x.df != y.df) return x.df > y.df;
    if (x.cf != y.cf) return x.cf > y.cf;
    return x.word < y.word;
}

void Trie::computeTopWords() {
    top_.clear();
    auto byRank = [this](uint32_t a, uint32_t b) { return better(a, b); };
    std::vector<uint32_t> candidates;

    // A child always has a higher index than its parent, so going from the
    // last node to the first handles every child before its parent.
    for (size_t n = nodes_.size(); n-- > 0;) {
        Node& node = nodes_[n];
        candidates.clear();
        if (node.wordID != NONE) candidates.push_back(node.wordID);
        for (uint32_t c = node.firstChild; c != NONE; c = nodes_[c].nextSibling) {
            const Node& child = nodes_[c];
            candidates.insert(candidates.end(), top_.begin() + child.topStart,
                              top_.begin() + child.topStart + child.topCount);
        }
        size_t keep = std::min(candidates.size(), TRIE_TOP_K);
        std::partial_sort(candidates.begin(), candidates.begin() + keep, candidates.end(), byRank);
        node.topStart = static_cast<uint32_t>(top_.size());
        node.topCount = static_cast<uint8_t>(keep);
        top_.insert(top_.end(), candidates.begin(), candidates.begin() + keep);
    }
    top_.shrink_to_fit();
}

std::vector<Suggestion> Trie::suggest(const std::string& prefix, size_t k) const {
    std::vector<Suggestion> result;
    std::string lower = prefix;
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    uint32_t start = findNode(lower);
    if (start == NONE || k == 0) return result;

    std::vector<uint32_t> ids;
    const Node& node = nodes_[start];
    if (k <= node.topCount || node.topCount < TRIE_TOP_K) {
        // The stored list holds the answer (a short list = every word below).
        ids.assign(top_.begin() + node.topStart,
                   top_.begin() + node.topStart + std::min<size_t>(k, node.topCount));
    } else {
        // More than TRIE_TOP_K wanted: collect every word below the node.
        std::vector<uint32_t> stack(1, start);
        while (!stack.empty()) {
            uint32_t n = stack.back();
            stack.pop_back();
            if (nodes_[n].wordID != NONE) ids.push_back(nodes_[n].wordID);
            for (uint32_t c = nodes_[n].firstChild; c != NONE; c = nodes_[c].nextSibling) {
                stack.push_back(c);
            }
        }
        size_t keep = std::min(ids.size(), k);
        std::partial_sort(ids.begin(), ids.begin() + keep, ids.end(),
                          [this](uint32_t a, uint32_t b) { return better(a, b); });
        ids.resize(keep);
    }

    for (uint32_t id : ids) {
        const WordInfo& info = lexicon_->get(id);
        Suggestion s;
        s.word = info.word;
        s.wordID = id;
        s.df = info.df;
        result.push_back(s);
    }
    return result;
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
    return nodes_.capacity() * sizeof(Node) + top_.capacity() * sizeof(uint32_t);
}
