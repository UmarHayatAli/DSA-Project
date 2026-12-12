// ---------------------------------------------------------------
// search.h
//
// SEARCH: finds the cases that contain ALL words of a query and ranks them.
//
//   query "breach of contract"
//     -> tokenizer : breach, of, contract       (same cleaning as indexing)
//     -> lexicon   : wordIDs                     (a word not in the lexicon
//                                                 means no case can match)
//     -> barrels   : the list of every word      (BarrelReader, only the
//                                                 needed lists are read)
//     -> intersect : cases that contain every word
//     -> rank      : a score for every such case, keep the best ones
//
// INTERSECTION: every list is sorted by docID. The lists are taken from the
// shortest to the longest; the docIDs of the shortest list are the first
// candidates, and each next list only keeps the candidates it also contains
// (found with binary search from the last match on). So the work depends on
// the shortest list, not on the longest one.
//
// RANKING: score = relevance x proximity x early x metadata
//   relevance  BM25, the standard text ranking formula: for every query word
//              idf x tf (k1 + 1) / (tf + k1 (1 - b + b len / avgLen))
//                idf = log(1 + N / df)   rare words count more (a word in
//                      every case still counts log 2, never 0)
//                tf  = hits in the case, a hit in the case title counts
//                      TITLE_WEIGHT times (like the "fancy hits" of the paper)
//                len = words in the case (long cases do not win only by length)
//   proximity  several words: 1 + PROXIMITY_WEIGHT x (m - 1) / window, where
//              window = the smallest span of positions that contains every
//              query word (m words next to each other give the full bonus)
//   early      1 + EARLY_WEIGHT x 100 / (100 + first position of a query word)
//              (words in the title / headnotes at the start count a bit more)
//   metadata   1 + PAGERANK_WEIGHT x PageRank percentile
//                + RECENT_WEIGHT x how recent the decision is (0 oldest, 1 newest)
//                + SUPREME_WEIGHT if the case is from the Supreme Court
// The top results are kept with partial sorting (no full sort of all matches).
//
// AUTOCOMPLETE: open() also builds a trie of every lexicon word (trie.h).
// complete("breach of con") finishes the LAST word of what is typed, the most
// frequent words first: "breach of contract", "breach of control", ...
// ---------------------------------------------------------------
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "barrels.h"
#include "docindex.h"
#include "lexicon.h"
#include "trie.h"

// Ranking weights (see above).
const double BM25_K1 = 1.2;
const double BM25_B = 0.75;
const double TITLE_WEIGHT = 5.0;       // one title hit counts like 5 hits in the text
const double PROXIMITY_WEIGHT = 1.0;   // words next to each other: score x 2
const double EARLY_WEIGHT = 0.2;       // query word at the very start: score x 1.2
const double PAGERANK_WEIGHT = 0.5;    // most cited case: score x 1.5
const double RECENT_WEIGHT = 0.2;      // newest case: + 0.2
const double SUPREME_WEIGHT = 0.1;     // Supreme Court: + 0.1

// One ranked case.
struct SearchHit {
    uint32_t docID = 0;
    double score = 0;
};

// Everything one search returns.
struct SearchResults {
    std::vector<std::string> words;          // the cleaned query words (each once)
    std::vector<std::string> unknownWords;   // words not in any case (then no match)
    uint32_t totalMatches = 0;               // cases that contain every word
    std::vector<SearchHit> top;              // the best cases, best first
    double milliseconds = 0;                 // time of the whole search
};

class SearchEngine {
public:
    SearchEngine() = default;
    // The trie points to lexicon_, so an engine must not be copied.
    SearchEngine(const SearchEngine&) = delete;
    SearchEngine& operator=(const SearchEngine&) = delete;

    // Load lexicon.bin, docindex.bin and the barrel table from `indexDir`
    // (the folder written by build_index). Returns false and a message in
    // `error` if a file is missing or the files do not belong together.
    bool open(const std::string& indexDir, std::string& error);

    // Search for the cases that contain every word of `query`, best first,
    // at most `maxResults` of them.
    SearchResults search(const std::string& query, size_t maxResults = 10);

    // Autocomplete: up to `k` ways to finish the last word of `typed`, the
    // most frequent words first, each returned as the whole query
    // ("Breach of con" -> "Breach of contract", ...; the text before the last
    // word stays as typed). Nothing if `typed` is empty or ends with a space
    // or punctuation (the last word is already finished).
    std::vector<std::string> complete(const std::string& typed, size_t k = TRIE_TOP_K) const;

    const DocIndex& docs() const { return docs_; }
    const Lexicon& lexicon() const { return lexicon_; }
    const Trie& trie() const { return trie_; }

private:
    double metadataFactor(uint32_t docID) const;

    Lexicon lexicon_;
    DocIndex docs_;
    BarrelReader barrels_;
    Trie trie_;                // every lexicon word, for complete()
    double avgLength_ = 1;
    uint32_t minYear_ = 0, maxYear_ = 0;
};
