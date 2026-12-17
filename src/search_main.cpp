// ---------------------------------------------------------------
// search_main.cpp
//
// Command-line search over the index built by build_index.
//
// Usage:
//   search <index folder>              type queries, one per line (empty line = quit)
//   search <index folder> <query ...>  run one query and exit
//   add --semantic after the folder to also find similar words (needs
//   vectors.bin, made by scripts/download_glove.py)
//   e.g. search index_sample negligence
//        search index breach of contract
//        search index --semantic stolen automobile
// ---------------------------------------------------------------

#include <chrono>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <string>

#include "search.h"

static std::string formatDate(uint32_t date) {
    if (date == 0) return "????";
    char text[16];
    std::snprintf(text, sizeof(text), "%04u-%02u-%02u", date / 10000, date / 100 % 100, date % 100);
    return text;
}

static void printResults(const SearchEngine& engine, const SearchResults& r) {
    std::cout << "words:";
    for (const std::string& w : r.words) std::cout << " " << w;
    std::cout << "\n";
    if (r.words.empty()) {
        std::cout << "no searchable words in the query\n";
        return;
    }
    if (!r.unknownWords.empty()) {
        std::cout << "not in any case:";
        for (const std::string& w : r.unknownWords) std::cout << " " << w;
        std::cout << "\n";
    }
    if (r.semantic) {
        std::cout << "similar words added:";
        if (r.addedWords.empty()) std::cout << " none";
        for (const AddedWord& a : r.addedWords) {
            std::cout << " " << a.word << " (" << a.forWord << " " << std::fixed
                      << std::setprecision(2) << a.similarity << ")";
        }
        std::cout << "\n";
    }
    std::cout << r.totalMatches << " cases contain every word, best " << r.top.size()
              << " shown, search took " << std::fixed << std::setprecision(1) << r.milliseconds
              << " ms\n";
    for (size_t i = 0; i < r.top.size(); i++) {
        const DocInfo& d = engine.docs().get(r.top[i].docID);
        std::cout << std::setw(3) << (i + 1) << ". " << d.title << "  (" << d.citation << ", "
                  << formatDate(d.date) << ", " << courtName(d.court) << ")  docID "
                  << r.top[i].docID << "  score " << std::setprecision(2) << r.top[i].score
                  << "\n";
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: search <index folder> [--semantic] [query ...]\n";
        return 1;
    }
    int firstWord = 2;
    bool semantic = false;
    if (argc > 2 && std::string(argv[2]) == "--semantic") {
        semantic = true;
        firstWord = 3;
    }
    auto start = std::chrono::steady_clock::now();
    SearchEngine engine;
    std::string error;
    if (!engine.open(argv[1], error)) {
        std::cerr << "Error: " << error << "\n";
        return 1;
    }
    double loadMs = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - start).count();
    std::cout << "loaded " << engine.docs().size() << " cases, " << engine.lexicon().size()
              << " words in " << std::fixed << std::setprecision(0) << loadMs << " ms; lists of the "
              << engine.hotWords() << " most common words in RAM ("
              << engine.hotBytes() / (1024 * 1024) << " MB)\n";
    if (semantic && !engine.hasVectors()) {
        std::cout << "semantic search is off: no vectors.bin in " << argv[1]
                  << " (run: python scripts/download_glove.py " << argv[1] << ")\n";
    }

    if (argc > firstWord) {   // one query from the command line
        std::string query;
        for (int i = firstWord; i < argc; i++) {
            query += (i > firstWord ? " " : "") + std::string(argv[i]);
        }
        printResults(engine, engine.search(query, 10, semantic));
        return 0;
    }
    std::string line;
    while (std::cout << "\nsearch> " << std::flush, std::getline(std::cin, line) && !line.empty()) {
        printResults(engine, engine.search(line, 10, semantic));
    }
    return 0;
}
