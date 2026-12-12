// ---------------------------------------------------------------
// autocomplete_main.cpp
//
// Command-line autocomplete over the index built by build_index: finishes
// the last word of what is typed, the most frequent words first.
//
// Usage:
//   autocomplete <index folder>              type text, one line at a time (empty line = quit)
//   autocomplete <index folder> <text ...>   complete one text and exit
//   autocomplete <index folder> --bench      time a suggestion for every prefix
//                                            (1 to 5 letters) of every lexicon word
//   e.g. autocomplete index_sample negl
//        autocomplete index breach of con
// ---------------------------------------------------------------

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "search.h"

using Clock = std::chrono::steady_clock;

static double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

static void printCompletions(const SearchEngine& engine, const std::string& typed) {
    auto start = Clock::now();
    std::vector<std::string> list = engine.complete(typed);
    double ms = msSince(start);

    std::cout << list.size() << " suggestions in " << std::fixed << std::setprecision(3) << ms
              << " ms\n";
    for (size_t i = 0; i < list.size(); i++) {
        // The completed word is the end of the suggestion; show its df.
        size_t from = list[i].size();
        while (from > 0 && std::isalnum(static_cast<unsigned char>(list[i][from - 1]))) from--;
        uint32_t wordID = 0;
        uint32_t df = engine.lexicon().lookup(list[i].substr(from), wordID)
                          ? engine.lexicon().get(wordID).df
                          : 0;
        std::cout << std::setw(4) << (i + 1) << ". " << list[i] << "  (in " << df << " cases)\n";
    }
}

// Suggest for every distinct prefix (1 to 5 letters) of every lexicon word.
static void bench(const SearchEngine& engine) {
    std::set<std::string> prefixes;
    const Lexicon& lex = engine.lexicon();
    for (uint32_t id = 0; id < lex.size(); id++) {
        const std::string& w = lex.get(id).word;
        for (size_t n = 1; n <= w.size() && n <= 5; n++) prefixes.insert(w.substr(0, n));
    }
    double total = 0, slowest = 0;
    std::string slowestPrefix;
    size_t suggestions = 0;
    for (const std::string& p : prefixes) {
        auto start = Clock::now();
        suggestions += engine.trie().suggest(p).size();
        double ms = msSince(start);
        total += ms;
        if (ms > slowest) { slowest = ms; slowestPrefix = p; }
    }
    std::cout << "prefixes        : " << prefixes.size() << " (1 to 5 letters)\n"
              << "suggestions     : " << suggestions << "\n"
              << std::fixed << std::setprecision(4)
              << "average time    : " << total / prefixes.size() << " ms\n"
              << "slowest         : " << slowest << " ms (\"" << slowestPrefix << "\")\n"
              << "all together    : " << std::setprecision(1) << total << " ms\n";
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: autocomplete <index folder> [text ... | --bench]\n";
        return 1;
    }
    auto start = Clock::now();
    SearchEngine engine;
    std::string error;
    if (!engine.open(argv[1], error)) {
        std::cerr << "Error: " << error << "\n";
        return 1;
    }
    const Trie& trie = engine.trie();
    std::cout << "loaded " << engine.lexicon().size() << " words in " << std::fixed
              << std::setprecision(0) << msSince(start) << " ms (trie: " << trie.nodeCount()
              << " nodes, " << std::setprecision(1) << trie.memoryBytes() / 1048576.0
              << " MB)\n";

    if (argc == 3 && std::string(argv[2]) == "--bench") {
        bench(engine);
        return 0;
    }
    if (argc > 2) {   // one text from the command line
        std::string typed;
        for (int i = 2; i < argc; i++) typed += (i > 2 ? " " : "") + std::string(argv[i]);
        printCompletions(engine, typed);
        return 0;
    }
    std::string line;
    while (std::cout << "\ncomplete> " << std::flush, std::getline(std::cin, line) && !line.empty()) {
        printCompletions(engine, line);
    }
    return 0;
}
