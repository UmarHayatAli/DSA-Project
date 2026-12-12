// ---------------------------------------------------------------
// semantic.h
//
// WORD VECTORS for SEMANTIC SEARCH: finds words with a similar meaning.
//
// GloVe (Stanford NLP, "glove.6B.100d") gives every English word a vector of
// 100 numbers, learned from how words are used in 6 billion words of text.
// Words used in the same way point in almost the same direction:
//
//   cosine(a, b) = (a . b) / (|a| x |b|)       (written by us, no library)
//     a . b = a[0] b[0] + a[1] b[1] + ... + a[99] b[99]
//     |a|   = sqrt(a . a), the length of a     (computed ONCE per word at load)
//   1 = same direction (same meaning), 0 = unrelated
//
//   cosine("automobile", "car") is high, cosine("automobile", "banana") low.
//
// scripts/download_glove.py keeps only the vectors of our lexicon words and
// writes them to <index>/vectors.bin (layout in that script). Here they are
// loaded into ONE std::vector<float> (row r = values[r x dim ... r x dim +
// dim - 1]); a wordID -> row table finds a word's vector in O(1).
//
// similarWords(word, k) compares the word with EVERY other vector (about
// 100,000 x 100 multiplications, a few ms) and keeps the k most similar ones
// with a min-heap of size k: the root is the worst of the best k so far, so a
// new word only enters if it beats the root (O(n log k), no full sort).
// ---------------------------------------------------------------
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// One similar word.
struct SimilarWord {
    uint32_t wordID = 0;
    float similarity = 0;   // cosine, at most 1
};

class WordVectors {
public:
    // Load <path> (vectors.bin). `lexiconSize` = number of words in the
    // lexicon of the same index: a file made for another lexicon is refused.
    // Returns false and a message in `error` if the file is missing or wrong.
    bool load(const std::string& path, size_t lexiconSize, std::string& error);

    bool has(uint32_t wordID) const {
        return wordID < row_.size() && row_[wordID] != NONE;
    }
    size_t size() const { return wordOf_.size(); }   // words that have a vector
    uint32_t dimension() const { return dim_; }
    size_t memoryBytes() const;

    // Cosine similarity of two words; 0 if one of them has no vector (or a
    // vector of length 0).
    float cosine(uint32_t wordA, uint32_t wordB) const;

    // The k words most similar to `wordID` (the word itself not included),
    // most similar first; equal similarity: lower wordID first. Only words
    // for which `accept(wordID)` is true are considered (no filter if empty).
    // Nothing if the word has no vector.
    std::vector<SimilarWord> similarWords(uint32_t wordID, size_t k,
                                          const std::function<bool(uint32_t)>& accept = {}) const;

private:
    static constexpr uint32_t NONE = UINT32_MAX;

    const float* vectorOf(uint32_t row) const { return &values_[size_t(row) * dim_]; }

    uint32_t dim_ = 0;
    std::vector<uint32_t> row_;       // wordID -> row, NONE = no vector
    std::vector<uint32_t> wordOf_;    // row -> wordID
    std::vector<float> values_;       // all vectors, one row after another
    std::vector<float> length_;       // row -> |vector|, computed once
};
