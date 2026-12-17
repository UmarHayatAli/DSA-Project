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
#include <filesystem>
#include <fstream>
#include <set>

#include "forward_index.h"   // hitPosition, hitInTitle
#include "indexer.h"         // indexCase, tokenizeCase (adding cases)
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
    // The barrels hold the words of the built cases; words that only added
    // cases have come after them in the lexicon (wordID >= barrels_.size()).
    if (barrels_.size() > lexicon_.size()) {
        error = "the barrels and the lexicon in " + indexDir + " do not belong together";
        return false;
    }
    const uint32_t baseWords = static_cast<uint32_t>(barrels_.size());
    if (!added_.load(indexDir, static_cast<uint32_t>(docs_.size()), baseWords, error)) {
        return false;
    }
    for (uint32_t w = baseWords; w < lexicon_.size(); w++) {
        if (!added_.find(w)) {
            error = "word \"" + lexicon_.get(w).word + "\" is in the lexicon but in no barrel of " +
                    indexDir + " (added.bin is missing or old)";
            return false;
        }
    }
    dir_ = indexDir;
    if (!loadHotLists(HOT_LIST_BYTES)) {
        error = "cannot read the barrels in " + indexDir;
        return false;
    }

    computeStats();
    trie_.build(lexicon_);   // for autocomplete

    // Word vectors for semantic search: optional (made by download_glove.py).
    // They were made for the lexicon as build_index wrote it, so they are
    // checked against the built words; added words simply have no vector.
    vectors_ = WordVectors();
    const std::string vectorsPath = indexDir + "/vectors.bin";
    if (std::filesystem::exists(vectorsPath) && !vectors_.load(vectorsPath, baseWords, error)) {
        return false;
    }
    return true;
}

void SearchEngine::computeStats() {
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
    maxSemanticDf_ = static_cast<uint32_t>(SEMANTIC_MAX_DF_SHARE * docs_.size());
}

bool SearchEngine::readList(uint32_t wordID, PostingList& list) {
    list.wordID = wordID;
    list.docs.clear();
    if (wordID < barrels_.size() && !barrels_.read(wordID, list)) return false;
    // Added cases have bigger docIDs than all built ones: appending keeps the
    // list sorted by docID.
    if (const PostingList* more = added_.find(wordID)) {
        list.docs.insert(list.docs.end(), more->docs.begin(), more->docs.end());
    }
    return true;
}

bool SearchEngine::loadHotLists(size_t maxBytes) {
    hot_.clear();
    hotIndex_.assign(barrels_.size(), NO_HOT);
    hotCount_ = hotBytes_ = 0;
    // Words of the barrels, most common (highest df) first.
    std::vector<uint32_t> ids(barrels_.size());
    for (uint32_t w = 0; w < ids.size(); w++) ids[w] = w;
    std::sort(ids.begin(), ids.end(), [this](uint32_t a, uint32_t b) {
        return lexicon_.get(a).df > lexicon_.get(b).df;
    });
    for (uint32_t w : ids) {
        // Bytes in RAM: each posting (docID + its hit vector) and its hits.
        size_t bytes = sizeof(PostingList);
        PostingList list;
        if (!barrels_.read(w, list)) return false;
        for (const Posting& p : list.docs) bytes += sizeof(Posting) + p.hits.capacity() * sizeof(uint32_t);
        if (hotBytes_ + bytes > maxBytes) break;   // the next words are rarer: stop here
        hotIndex_[w] = static_cast<uint32_t>(hot_.size());
        hot_.push_back(std::move(list));
        hotBytes_ += bytes;
    }
    hotCount_ = hot_.size();
    return true;
}

const PostingList* SearchEngine::listOf(uint32_t wordID, PostingList& scratch) {
    if (wordID < hotIndex_.size() && hotIndex_[wordID] != NO_HOT && !added_.find(wordID)) {
        return &hot_[hotIndex_[wordID]];   // in RAM: no disk read, no copy
    }
    return readList(wordID, scratch) ? &scratch : nullptr;
}

bool SearchEngine::addCases(const std::vector<nlohmann::json>& cases, AddResult& result,
                            std::string& error) {
    namespace fs = std::filesystem;
    auto start = std::chrono::steady_clock::now();
    result = AddResult();
    if (dir_.empty()) {
        error = "no index is open";
        return false;
    }

    // Work on copies: the engine only changes once every file is written.
    Lexicon lex = lexicon_;
    DocIndex docs = docs_;
    AddedBarrel added = added_;

    std::set<uint64_t> capIds;   // CAP ids already in the index (0 = none, e.g. plain text)
    for (uint32_t d = 0; d < docs.size(); d++) {
        if (docs.get(d).capId != 0) capIds.insert(docs.get(d).capId);
    }
    const std::string textPath = dir_ + "/added.jsonl";
    std::error_code ec;
    uint64_t offset = fs::exists(textPath) ? fs::file_size(textPath, ec) : 0;
    if (ec) {
        error = "cannot read the size of " + textPath;
        return false;
    }
    const size_t wordsBefore = lex.size();
    result.firstDocID = static_cast<uint32_t>(docs.size());

    std::string newLines;   // what is appended to added.jsonl
    std::vector<Token> tokens;
    std::vector<uint32_t> wordIDs;
    ForwardDoc record;
    for (size_t i = 0; i < cases.size(); i++) {
        const nlohmann::json& c = cases[i];
        const std::string which = "case " + std::to_string(i + 1);
        if (!c.is_object()) {
            result.skipped.push_back(which + ": not a JSON object");
            continue;
        }
        uint64_t capId = 0;
        if (c.contains("id") && c["id"].is_number_integer()) capId = c["id"].get<uint64_t>();
        if (capId != 0 && capIds.count(capId)) {
            result.skipped.push_back(which + ": CAP id " + std::to_string(capId) +
                                     " is already in the index");
            continue;
        }
        if (tokenizeCase(c, tokens), tokens.empty()) {
            result.skipped.push_back(which + ": no text (name, head matter or opinions)");
            continue;
        }
        // One line of added.jsonl (dump() never writes a line break inside).
        const std::string line =
            c.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        indexCase(c, offset, static_cast<uint32_t>(line.size()), docs, lex, tokens, wordIDs,
                  record);
        if (!added.add(record)) {
            error = "internal error: docID " + std::to_string(record.docID) + " out of order";
            return false;
        }
        newLines += line;
        newLines += '\n';
        offset += line.size() + 1;
        if (capId != 0) capIds.insert(capId);
        result.added++;
    }
    result.newWords = static_cast<uint32_t>(lex.size() - wordsBefore);
    auto finish = [&]() {
        result.milliseconds = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - start).count();
        return true;
    };
    if (result.added == 0) return finish();

    // 1. Write the new lexicon, document index and added barrel as .tmp files.
    const std::string lexPath = dir_ + "/lexicon.bin", docPath = dir_ + "/docindex.bin";
    const std::string addPath = addedBarrelPath(dir_);
    if (!lex.saveBinary(lexPath + ".tmp") || !docs.saveBinary(docPath + ".tmp")) {
        error = "could not write the lexicon or the document index in " + dir_;
        return false;
    }
    if (!added.write(addPath + ".tmp", error)) return false;

    // 2. Append the cases' text (the document index points into it).
    {
        std::ofstream text(textPath, std::ios::binary | std::ios::app);
        if (!text || !text.write(newLines.data(), static_cast<std::streamsize>(newLines.size()))) {
            error = "could not write " + textPath;
            return false;
        }
    }

    // 3. Replace the old files (each rename is one step).
    for (const std::string& path : {addPath, docPath, lexPath}) {
        fs::rename(path + ".tmp", path, ec);
        if (ec) {
            error = "could not replace " + path + ": " + ec.message();
            return false;
        }
    }

    // 4. Use the new index in memory.
    lexicon_ = std::move(lex);
    docs_ = std::move(docs);
    added_ = std::move(added);
    trie_.build(lexicon_);
    computeStats();
    return finish();
}

std::vector<SimilarWord> SearchEngine::similarTo(uint32_t wordID) const {
    std::vector<SimilarWord> result;
    if (!vectors_.has(wordID) || lexicon_.get(wordID).df > maxSemanticDf_) return result;
    auto notCommon = [this](uint32_t id) { return lexicon_.get(id).df <= maxSemanticDf_; };
    for (const SimilarWord& s : vectors_.similarWords(wordID, SEMANTIC_EXTRA_WORDS, notCommon)) {
        if (s.similarity >= SEMANTIC_MIN_SIMILARITY) result.push_back(s);
    }
    return result;
}

std::vector<Suggestion> SearchEngine::suggestLastWord(const std::string& typed, size_t k,
                                                      size_t& lastWordStart) const {
    // The last word = the letters and digits at the end of `typed` (the same
    // characters the tokenizer keeps in a word).
    auto inWord = [](char c) {
        unsigned char u = static_cast<unsigned char>(c);
        return u < 128 && std::isalnum(u);
    };
    size_t start = typed.size();
    while (start > 0 && inWord(typed[start - 1])) start--;
    lastWordStart = start;

    const std::string partial = typed.substr(start);
    if (partial.empty() || partial.size() > MAX_WORD_LENGTH) return {};
    return trie_.suggest(partial, k);
}

std::vector<std::string> SearchEngine::complete(const std::string& typed, size_t k) const {
    size_t start = 0;
    std::vector<std::string> result;
    for (const Suggestion& s : suggestLastWord(typed, k, start)) {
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

namespace {

// The cases of one query word GROUP (the word and its similar words): every
// case that contains at least one word of the group, sorted by docID.
struct GroupList {
    std::vector<uint32_t> docIDs;
    // The words of the group in case docIDs[i] are entries[first[i] ... first[i + 1] - 1]:
    // (word number in `lists`, index of the case in that word's list).
    std::vector<uint32_t> first;
    std::vector<std::pair<uint32_t, uint32_t>> entries;
};

// Merge the (docID-sorted) lists of the words `terms` into one GroupList.
void mergeGroup(const std::vector<uint32_t>& terms, const std::vector<const PostingList*>& lists,
                GroupList& out) {
    std::vector<size_t> at(terms.size(), 0);
    while (true) {
        uint32_t next = UINT32_MAX;
        bool any = false;
        for (size_t i = 0; i < terms.size(); i++) {
            const std::vector<Posting>& docs = lists[terms[i]]->docs;
            if (at[i] < docs.size()) {
                any = true;
                next = std::min(next, docs[at[i]].docID);
            }
        }
        if (!any) break;
        out.first.push_back(static_cast<uint32_t>(out.entries.size()));
        out.docIDs.push_back(next);
        for (size_t i = 0; i < terms.size(); i++) {
            const std::vector<Posting>& docs = lists[terms[i]]->docs;
            if (at[i] < docs.size() && docs[at[i]].docID == next) {
                out.entries.push_back({terms[i], static_cast<uint32_t>(at[i])});
                at[i]++;
            }
        }
    }
    out.first.push_back(static_cast<uint32_t>(out.entries.size()));
}

}  // namespace

SearchResults SearchEngine::search(const std::string& query, size_t maxResults, bool semantic) {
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

    // 3. One group per query word: the word (weight 1) and, with semantic
    //    search, its similar words (weight SEMANTIC_WEIGHT x similarity).
    //    A word is used once, in the first group that wants it.
    const size_t m = wordIDs.size();
    std::vector<uint32_t> termWord;            // term t = word termWord[t] ...
    std::vector<double> termWeight;            // ... counted with this weight
    std::vector<std::vector<uint32_t>> groupTerms(m);
    for (size_t g = 0; g < m; g++) {
        groupTerms[g].push_back(static_cast<uint32_t>(termWord.size()));
        termWord.push_back(wordIDs[g]);
        termWeight.push_back(1.0);
    }
    result.semantic = semantic && hasVectors();
    if (result.semantic) {
        for (size_t g = 0; g < m; g++) {
            for (const SimilarWord& s : similarTo(wordIDs[g])) {
                if (std::find(termWord.begin(), termWord.end(), s.wordID) != termWord.end()) continue;
                groupTerms[g].push_back(static_cast<uint32_t>(termWord.size()));
                termWord.push_back(s.wordID);
                termWeight.push_back(SEMANTIC_WEIGHT * s.similarity);
                result.addedWords.push_back(
                    {lexicon_.get(s.wordID).word, lexicon_.get(wordIDs[g]).word, s.similarity});
            }
        }
    }

    // 4. Read the list of every word; merge each group's lists into one.
    //    Common words come from the hot lists in RAM; the rest from the barrels.
    std::vector<PostingList> scratch(termWord.size());
    std::vector<const PostingList*> lists(termWord.size());
    for (size_t t = 0; t < termWord.size(); t++) {
        lists[t] = listOf(termWord[t], scratch[t]);
        if (!lists[t]) return finish();
    }
    std::vector<GroupList> groups(m);
    for (size_t g = 0; g < m; g++) mergeGroup(groupTerms[g], lists, groups[g]);

    // Groups with the fewest cases first (without semantic search: the
    // rarest word first).
    std::vector<size_t> order(m);
    for (size_t g = 0; g < m; g++) order[g] = g;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return groups[a].docIDs.size() < groups[b].docIDs.size();
    });

    // 5. Intersect. match[c][i] = index of candidate c in group order[i].
    const GroupList& shortest = groups[order[0]];
    std::vector<std::vector<uint32_t>> match;
    match.reserve(shortest.docIDs.size());
    for (uint32_t k = 0; k < shortest.docIDs.size(); k++) match.push_back({k});
    for (size_t i = 1; i < m && !match.empty(); i++) {
        const std::vector<uint32_t>& docs = groups[order[i]].docIDs;
        auto from = docs.begin();
        size_t kept = 0;
        for (std::vector<uint32_t>& cand : match) {
            uint32_t docID = shortest.docIDs[cand[0]];
            from = std::lower_bound(from, docs.end(), docID);
            if (from == docs.end()) break;
            if (*from == docID) {
                cand.push_back(static_cast<uint32_t>(from - docs.begin()));
                if (&match[kept] != &cand) match[kept] = std::move(cand);
                kept++;
            }
        }
        match.resize(kept);
    }
    result.totalMatches = static_cast<uint32_t>(match.size());

    // 6. Score every matching case.
    const double N = static_cast<double>(docs_.size());
    std::vector<double> idf(termWord.size());
    for (size_t t = 0; t < termWord.size(); t++) {
        double df = lexicon_.get(termWord[t]).df;
        idf[t] = std::log(1.0 + N / df);
    }
    std::vector<SearchHit> scored;
    scored.reserve(match.size());
    std::vector<const std::vector<uint32_t>*> hitLists(m);
    std::vector<std::vector<uint32_t>> groupHits(m);   // hits of several words of one group
    for (const std::vector<uint32_t>& cand : match) {
        uint32_t docID = shortest.docIDs[cand[0]];
        double len = std::max<uint32_t>(1, docs_.get(docID).wordCount);
        double relevance = 0;
        uint32_t firstPosition = UINT32_MAX;
        for (size_t i = 0; i < m; i++) {
            const GroupList& group = groups[order[i]];
            const uint32_t from = group.first[cand[i]], to = group.first[cand[i] + 1];
            for (uint32_t e = from; e < to; e++) {
                const uint32_t t = group.entries[e].first;
                const std::vector<uint32_t>& hits = lists[t]->docs[group.entries[e].second].hits;
                double tf = 0;
                for (uint32_t h : hits) tf += hitInTitle(h) ? TITLE_WEIGHT : 1.0;
                relevance += termWeight[t] * idf[t] * tf * (BM25_K1 + 1) /
                             (tf + BM25_K1 * (1 - BM25_B + BM25_B * len / avgLength_));
                firstPosition = std::min(firstPosition, hitPosition(hits.front()));
            }
            if (to - from == 1) {
                hitLists[i] = &lists[group.entries[from].first]->docs[group.entries[from].second].hits;
            } else {
                // Several words of the group are in the case: all their hits,
                // by position (a hit keeps its position in the high bits).
                groupHits[i].clear();
                for (uint32_t e = from; e < to; e++) {
                    const std::vector<uint32_t>& hits =
                        lists[group.entries[e].first]->docs[group.entries[e].second].hits;
                    groupHits[i].insert(groupHits[i].end(), hits.begin(), hits.end());
                }
                std::sort(groupHits[i].begin(), groupHits[i].end());
                hitLists[i] = &groupHits[i];
            }
        }
        double proximity = 1.0;
        if (m > 1) {
            double window = std::max<double>(smallestWindow(hitLists), double(m - 1));
            proximity += PROXIMITY_WEIGHT * double(m - 1) / window;
        }
        double early = 1.0 + EARLY_WEIGHT * 100.0 / (100.0 + firstPosition);
        scored.push_back({docID, relevance * proximity * early * metadataFactor(docID)});
    }

    // 7. Keep the best ones (ties: lower docID first, so results are stable).
    size_t k = std::min(maxResults, scored.size());
    std::partial_sort(scored.begin(), scored.begin() + k, scored.end(),
                      [](const SearchHit& a, const SearchHit& b) {
                          return a.score != b.score ? a.score > b.score : a.docID < b.docID;
                      });
    result.top.assign(scored.begin(), scored.begin() + k);
    return finish();
}
