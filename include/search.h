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
//
// SEMANTIC SEARCH (search(query, n, true)): open() also loads the GloVe word
// vectors (vectors.bin, semantic.h) if the index folder has them. Every
// query word then becomes a GROUP: the word itself and up to
// SEMANTIC_EXTRA_WORDS similar words (cosine at least SEMANTIC_MIN_SIMILARITY):
//   "stolen automobile" -> stolen AND (automobile OR car OR vehicle OR truck)
// A case must still match every group, but any word of a group will do. A hit
// of a similar word counts SEMANTIC_WEIGHT x similarity of a hit of the typed
// word (in BM25, each word with its own idf), so cases with the typed words
// still come first. Proximity and "early" use the hits of the whole group.
// Words in more than SEMANTIC_MAX_DF_SHARE of all cases ("the", "court") are
// never expanded and never added: they would match almost every case.
// Without semantic search every group is one word, exactly as before.
//
// ADDING CASES (addCases): new cases are indexed with the same steps as
// build_index (indexer.h) and can be searched at once, without rebuilding:
//   - the lexicon and the document index grow (new docIDs and wordIDs come
//     after the built ones) and are saved again,
//   - the cases' word lists go to the added barrel (added.h); the 20 big
//     barrels are never changed,
//   - the cases' JSON lines are appended to <index>/added.jsonl (the document
//     index points there for added cases, like it points into cases.jsonl
//     for built ones),
//   - the trie, the average case length and the year range are updated.
// search() reads every word's list from its barrel AND the added barrel.
//
// HOT LISTS (a cache in RAM): the lists of the most common words ("the",
// "of", "and", ...) are the longest (36 MB for "the") and the most searched,
// so reading them from disk is the slowest part of a search, worst on a slow
// cloud disk. open() therefore keeps the lists of the words with the highest
// df in memory (at most HOT_LIST_BYTES), and search() uses them directly,
// without reading or copying. Every other word is still read from its barrel.
// The added barrel is still read for every word, hot or not.
// ---------------------------------------------------------------
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "added.h"
#include "barrels.h"
#include "docindex.h"
#include "lexicon.h"
#include "semantic.h"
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

// Semantic search (see above).
// Hot lists kept in RAM by open(): the most common words, up to this many bytes.
const size_t HOT_LIST_BYTES = 150u << 20;   // 150 MB

const size_t SEMANTIC_EXTRA_WORDS = 3;         // similar words added per query word
const double SEMANTIC_MIN_SIMILARITY = 0.7;    // cosine needed to be added (0.6 added noise)
const double SEMANTIC_WEIGHT = 0.5;            // a similar word's hit: 0.5 x similarity
const double SEMANTIC_MAX_DF_SHARE = 0.5;      // words in more cases are not used

// One ranked case.
struct SearchHit {
    uint32_t docID = 0;
    double score = 0;
};

// A similar word that semantic search added to the query.
struct AddedWord {
    std::string word;        // e.g. "car"
    std::string forWord;     // the query word it is similar to, e.g. "automobile"
    float similarity = 0;    // cosine of the two word vectors
};

// Everything one search returns.
struct SearchResults {
    std::vector<std::string> words;          // the cleaned query words (each once)
    std::vector<std::string> unknownWords;   // words not in any case (then no match)
    uint32_t totalMatches = 0;               // cases that contain every word
    std::vector<SearchHit> top;              // the best cases, best first
    bool semantic = false;                   // similar words were looked for
    std::vector<AddedWord> addedWords;       // the similar words added to the query
    double milliseconds = 0;                 // time of the whole search
};

// What addCases() did.
struct AddResult {
    uint32_t added = 0;                  // cases added
    uint32_t firstDocID = 0;             // docID of the first added case
    uint32_t newWords = 0;               // words that were in no case before
    std::vector<std::string> skipped;    // one line per case NOT added, with the reason
    double milliseconds = 0;             // time of the whole addition (with saving)
};

class SearchEngine {
public:
    SearchEngine() = default;
    // The trie points to lexicon_, so an engine must not be copied.
    SearchEngine(const SearchEngine&) = delete;
    SearchEngine& operator=(const SearchEngine&) = delete;

    // Load lexicon.bin, docindex.bin and the barrel table from `indexDir`
    // (the folder written by build_index), and vectors.bin if it is there
    // (scripts/download_glove.py). Returns false and a message in `error` if
    // a file is missing or the files do not belong together.
    bool open(const std::string& indexDir, std::string& error);

    // Search for the cases that contain every word of `query`, best first,
    // at most `maxResults` of them. With `semantic`, words similar to the
    // query words count too (see above); without vectors.bin it does nothing.
    SearchResults search(const std::string& query, size_t maxResults = 10,
                         bool semantic = false);

    // The similar words semantic search adds for `wordID` (most similar
    // first; empty without vectors or for a very common word).
    std::vector<SimilarWord> similarTo(uint32_t wordID) const;

    // Autocomplete: up to `k` ways to finish the last word of `typed`, the
    // most frequent words first, each returned as the whole query
    // ("Breach of con" -> "Breach of contract", ...; the text before the last
    // word stays as typed). Nothing if `typed` is empty or ends with a space
    // or punctuation (the last word is already finished).
    std::vector<std::string> complete(const std::string& typed, size_t k = TRIE_TOP_K) const;

    // The same suggestions as complete(), but only the words, each with its df
    // (the web page shows "in 6635 cases"). `lastWordStart` = where the last
    // word starts in `typed`, by the same rule as complete(): the letters and
    // digits at its end, so "breach-negl" and "contract,negl" complete "negl".
    std::vector<Suggestion> suggestLastWord(const std::string& typed, size_t k,
                                            size_t& lastWordStart) const;

    // Add new cases (each a JSON object like one line of cases.jsonl) to the
    // open index and save it.
    // A case is skipped (with the reason in result.skipped) if it is not a
    // JSON object, has no text, or its CAP id is already in the index.
    // All files are written first as .tmp and only then replace the old ones,
    // so if writing fails (false + `error`) the engine and its files are
    // unchanged. Not thread-safe: no search may run at the same time.
    bool addCases(const std::vector<nlohmann::json>& cases, AddResult& result, std::string& error);

    // Cases added with addCases (also in earlier runs), and whether a docID is one.
    uint32_t addedCases() const { return added_.numDocs(); }
    bool isAdded(uint32_t docID) const { return docID >= added_.baseDocs(); }

    const DocIndex& docs() const { return docs_; }
    const Lexicon& lexicon() const { return lexicon_; }
    const Trie& trie() const { return trie_; }
    const WordVectors& vectors() const { return vectors_; }
    bool hasVectors() const { return vectors_.size() > 0; }
    // Number of words whose list is kept in RAM, and their size in bytes.
    size_t hotWords() const { return hotCount_; }
    size_t hotBytes() const { return hotBytes_; }
    // Keep the lists of the most common words in RAM, at most maxBytes
    // (open() does this with HOT_LIST_BYTES; 0 = read every list from disk).
    bool loadHotLists(size_t maxBytes);

private:
    double metadataFactor(uint32_t docID) const;
    // A word's list: from its barrel (built cases) plus the added barrel.
    bool readList(uint32_t wordID, PostingList& list);
    // A word's list without copying: its hot list if it has one (and no added
    // cases), else read into `scratch`. Returns nullptr if reading fails.
    const PostingList* listOf(uint32_t wordID, PostingList& scratch);
    // Average case length, year range and the semantic df limit, from docs_.
    void computeStats();

    Lexicon lexicon_;
    DocIndex docs_;
    BarrelReader barrels_;
    AddedBarrel added_;        // lists of the cases added after build_index
    std::vector<PostingList> hot_;        // lists of the most common words, in RAM
    std::vector<uint32_t> hotIndex_;      // hotIndex_[wordID] = its place in hot_, or NO_HOT
    size_t hotCount_ = 0, hotBytes_ = 0;
    static constexpr uint32_t NO_HOT = UINT32_MAX;
    std::string dir_;          // the open index folder (addCases writes there)
    Trie trie_;               // every lexicon word, for complete()
    WordVectors vectors_;      // GloVe vectors of lexicon words (may be empty)
    uint32_t maxSemanticDf_ = 0;   // words in more cases are not used by semantic search
    double avgLength_ = 1;
    uint32_t minYear_ = 0, maxYear_ = 0;
};
