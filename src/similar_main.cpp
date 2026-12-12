// ---------------------------------------------------------------
// similar_main.cpp
//
// Shows the words most similar to a word (GloVe vectors and our own cosine
// similarity, see semantic.h), and which of them semantic search adds to a
// query. Needs <index folder>/vectors.bin (scripts/download_glove.py).
//
// Usage:
//   similar <index folder>               type words, one per line (empty line = quit)
//   similar <index folder> <word ...>    show each word and exit
//   e.g. similar index automobile
// ---------------------------------------------------------------

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "search.h"
#include "tokenizer.h"

using Clock = std::chrono::steady_clock;

static double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

static void showWord(const SearchEngine& engine, const std::string& typed) {
    std::vector<std::string> words = tokenizeQuery(typed);
    if (words.empty()) return;
    const std::string& word = words[0];
    const Lexicon& lex = engine.lexicon();
    uint32_t id = 0;
    if (!lex.lookup(word, id)) {
        std::cout << word << ": in no case\n";
        return;
    }
    std::cout << word << "  (in " << lex.get(id).df << " cases)\n";
    if (!engine.vectors().has(id)) {
        std::cout << "  no GloVe vector for this word\n";
        return;
    }
    auto start = Clock::now();
    std::vector<SimilarWord> list = engine.vectors().similarWords(id, 10);
    double ms = msSince(start);
    std::vector<SimilarWord> added = engine.similarTo(id);

    std::cout << "  10 most similar words (" << std::fixed << std::setprecision(1) << ms
              << " ms):\n";
    for (size_t i = 0; i < list.size(); i++) {
        const WordInfo& info = lex.get(list[i].wordID);
        bool isAdded = std::any_of(added.begin(), added.end(), [&](const SimilarWord& a) {
            return a.wordID == list[i].wordID;
        });
        std::cout << std::setw(5) << (i + 1) << ". " << std::left << std::setw(16) << info.word
                  << std::right << std::setprecision(3) << list[i].similarity << "  (in "
                  << info.df << " cases)" << (isAdded ? "  added by semantic search" : "")
                  << "\n";
    }
    std::cout << "  semantic search adds:";
    if (added.empty()) std::cout << " nothing";
    for (const SimilarWord& a : added) std::cout << " " << lex.get(a.wordID).word;
    std::cout << "\n";
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: similar <index folder> [word ...]\n";
        return 1;
    }
    auto start = Clock::now();
    SearchEngine engine;
    std::string error;
    if (!engine.open(argv[1], error)) {
        std::cerr << "Error: " << error << "\n";
        return 1;
    }
    if (!engine.hasVectors()) {
        std::cerr << "Error: no vectors.bin in " << argv[1]
                  << " (run: python scripts/download_glove.py " << argv[1] << ")\n";
        return 1;
    }
    const WordVectors& vec = engine.vectors();
    std::cout << "loaded " << engine.lexicon().size() << " words, " << vec.size()
              << " with a vector (" << vec.dimension() << " numbers each, " << std::fixed
              << std::setprecision(1) << vec.memoryBytes() / 1048576.0 << " MB) in "
              << std::setprecision(0) << msSince(start) << " ms\n";

    if (argc > 2) {
        for (int i = 2; i < argc; i++) showWord(engine, argv[i]);
        return 0;
    }
    std::string line;
    while (std::cout << "\nsimilar> " << std::flush, std::getline(std::cin, line) && !line.empty()) {
        showWord(engine, line);
    }
    return 0;
}
