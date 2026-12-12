// ---------------------------------------------------------------
// search.cpp
//
// Finds and ranks the cases that contain all words of a query
// (see search.h for the method and the ranking formula).
// ---------------------------------------------------------------

#include "search.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>

#include "forward_index.h"   // hitPosition, hitInTitle
#include "tokenizer.h"

bool SearchEngine::open(const std::string& indexDir, std::string& error) {
    if (!lexicon_.loadBinary(indexDir + "/lexicon.bin")) {
        error = "cannot load " + indexDir + "/lexicon.bin";
        return false;
    }
    if (!docs_.loadBinary(indexDir + "/docindex.bin")) {
        error = "cannot load " + indexDir + "/docindex.bin";
        return false;
    }
    if (!barrels_.open(indexDir)) {
        error = "cannot load the barrels in " + indexDir;
        return false;
    }
    if (barrels_.size() != lexicon_.size()) {
        error = "the barrels and the lexicon in " + indexDir + " do not belong together";
        return false;
    }

    // Average case length (for BM25) and the range of years (for recency).
    double totalWords = 0;
    minYear_ = UINT32_MAX;
    maxYear_ = 0;
    for (uint32_t d = 0; d < docs_.size(); d++) {
        const DocInfo& info = docs_.get(d);
        totalWords += info.wordCount;
        uint32_t year = info.date / 10000;
        if (year > 0) {
            minYear_ = std::min(minYear_, year);
            maxYear_ = std::max(maxYear_, year);
        }
    }
    avgLength_ = docs_.size() > 0 ? std::max(1.0, totalWords / docs_.size()) : 1.0;
    if (minYear_ > maxYear_) minYear_ = maxYear_ = 0;

    trie_.build(lexicon_);   // for autocomplete
    return true;
}

std::vector<std::string> SearchEngine::complete(const std::string& typed, size_t k) const {
    // The last word = the letters and digits at the end of `typed` (the same
    // characters the tokenizer keeps in a word).
    auto inWord = [](char c) {
        unsigned char u = static_cast<unsigned char>(c);
        return u < 128 && std::isalnum(u);
    };
    size_t start = typed.size();
    while (start > 0 && inWord(typed[start - 1])) start--;

    std::vector<std::string> result;
    const std::string partial = typed.substr(start);
    if (partial.empty() || partial.size() > MAX_WORD_LENGTH) return result;
    for (const Suggestion& s : trie_.suggest(partial, k)) {
        result.push_back(typed.substr(0, start) + s.word);
    }
    return result;
}

double SearchEngine::metadataFactor(uint32_t docID) const {
    const DocInfo& info = docs_.get(docID);
    double factor = 1.0;
    if (info.pagerank >= 0) factor += PAGERANK_WEIGHT * info.pagerank;
    uint32_t year = info.date / 10000;
    if (year > 0 && maxYear_ > minYear_) {
        factor += RECENT_WEIGHT * double(year - minYear_) / double(maxYear_ - minYear_);
    }
    if (info.court == COURT_SUPREME) factor += SUPREME_WEIGHT;
    return factor;
}

// Smallest span of positions that contains one hit of every list.
// Each list is sorted by position. Walks all lists together, always moving
// the list with the smallest current position (O(total hits x lists)).
static uint32_t smallestWindow(const std::vector<const std::vector<uint32_t>*>& hits) {
    const size_t m = hits.size();
    std::vector<size_t> at(m, 0);
    uint32_t best = UINT32_MAX;
    while (true) {
        uint32_t lo = UINT32_MAX, hi = 0;
        size_t loList = 0;
        for (size_t i = 0; i < m; i++) {
            uint32_t p = hitPosition((*hits[i])[at[i]]);
            if (p < lo) { lo = p; loList = i; }
            if (p > hi) hi = p;
        }
        best = std::min(best, hi - lo);
        if (best + 1 <= m) break;                     // cannot get smaller
        if (++at[loList] == hits[loList]->size()) break;
    }
    return best;
}

SearchResults SearchEngine::search(const std::string& query, size_t maxResults) {
    auto start = std::chrono::steady_clock::now();
    SearchResults result;

    // 1. Clean the query; each word once, in the order typed.
    for (const std::string& w : tokenizeQuery(query)) {
        if (std::find(result.words.begin(), result.words.end(), w) == result.words.end()) {
            result.words.push_back(w);
        }
    }

    // 2. wordIDs. A word that is in no case means no case can contain all words.
    std::vector<uint32_t> wordIDs;
    for (const std::string& w : result.words) {
        uint32_t id = 0;
        if (lexicon_.lookup(w, id)) wordIDs.push_back(id);
        else result.unknownWords.push_back(w);
    }
    auto finish = [&]() {
        result.milliseconds = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - start).count();
        return result;
    };
    if (wordIDs.empty() || !result.unknownWords.empty()) return finish();

    // 3. Read the lists, shortest (rarest word) first.
    std::sort(wordIDs.begin(), wordIDs.end(), [&](uint32_t a, uint32_t b) {
        return lexicon_.get(a).df < lexicon_.get(b).df;
    });
    const size_t m = wordIDs.size();
    std::vector<PostingList> lists(m);
    for (size_t i = 0; i < m; i++) {
        if (!barrels_.read(wordIDs[i], lists[i])) return finish();
    }

    // 4. Intersect. match[c][i] = index of candidate c in list i.
    std::vector<std::vector<uint32_t>> match;
    match.reserve(lists[0].docs.size());
    for (uint32_t k = 0; k < lists[0].docs.size(); k++) match.push_back({k});
    for (size_t i = 1; i < m && !match.empty(); i++) {
        const std::vector<Posting>& docs = lists[i].docs;
        auto from = docs.begin();
        size_t kept = 0;
        for (std::vector<uint32_t>& cand : match) {
            uint32_t docID = lists[0].docs[cand[0]].docID;
            from = std::lower_bound(from, docs.end(), docID,
                                    [](const Posting& p, uint32_t d) { return p.docID < d; });
            if (from == docs.end()) break;
            if (from->docID == docID) {
                cand.push_back(static_cast<uint32_t>(from - docs.begin()));
                if (&match[kept] != &cand) match[kept] = std::move(cand);
                kept++;
            }
        }
        match.resize(kept);
    }
    result.totalMatches = static_cast<uint32_t>(match.size());

    // 5. Score every matching case.
    const double N = static_cast<double>(docs_.size());
    std::vector<double> idf(m);
    for (size_t i = 0; i < m; i++) {
        double df = lexicon_.get(wordIDs[i]).df;
        idf[i] = std::log(1.0 + N / df);
    }
    std::vector<SearchHit> scored;
    scored.reserve(match.size());
    std::vector<const std::vector<uint32_t>*> hitLists(m);
    for (const std::vector<uint32_t>& cand : match) {
        uint32_t docID = lists[0].docs[cand[0]].docID;
        double len = std::max<uint32_t>(1, docs_.get(docID).wordCount);
        double relevance = 0;
        uint32_t firstPosition = UINT32_MAX;
        for (size_t i = 0; i < m; i++) {
            const std::vector<uint32_t>& hits = lists[i].docs[cand[i]].hits;
            hitLists[i] = &hits;
            double tf = 0;
            for (uint32_t h : hits) tf += hitInTitle(h) ? TITLE_WEIGHT : 1.0;
            relevance += idf[i] * tf * (BM25_K1 + 1) /
                         (tf + BM25_K1 * (1 - BM25_B + BM25_B * len / avgLength_));
            firstPosition = std::min(firstPosition, hitPosition(hits.front()));
        }
        double proximity = 1.0;
        if (m > 1) {
            double window = std::max<double>(smallestWindow(hitLists), double(m - 1));
            proximity += PROXIMITY_WEIGHT * double(m - 1) / window;
        }
        double early = 1.0 + EARLY_WEIGHT * 100.0 / (100.0 + firstPosition);
        scored.push_back({docID, relevance * proximity * early * metadataFactor(docID)});
    }

    // 6. Keep the best ones (ties: lower docID first, so results are stable).
    size_t k = std::min(maxResults, scored.size());
    std::partial_sort(scored.begin(), scored.begin() + k, scored.end(),
                      [](const SearchHit& a, const SearchHit& b) {
                          return a.score != b.score ? a.score > b.score : a.docID < b.docID;
                      });
    result.top.assign(scored.begin(), scored.begin() + k);
    return finish();
}
