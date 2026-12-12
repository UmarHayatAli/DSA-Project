// ---------------------------------------------------------------
// add_cases_main.cpp
//
// Adds new cases to a finished index, without rebuilding it
// (SearchEngine::addCases, see search.h). They can be searched at once.
//
// Usage:
//   add_cases <index folder> <file> [file ...]
//   e.g. add_cases index new_cases.jsonl
//        add_cases index_sample my_case.txt other_case.txt
//
// Files, by their ending:
//   .jsonl   one case per line, like cases.jsonl
//   .json    one case (a JSON object) or a list of cases (a JSON array)
//   .txt     one case as plain text: first line = title, then optional
//            "Date: YYYY-MM-DD" and "Court: ..." lines, then the text
// A case whose CAP id is already in the index, or that has no text, is
// skipped and reported. The course requires adding to take under 1 minute.
// ---------------------------------------------------------------

#include <cctype>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "indexer.h"
#include "search.h"

using json = nlohmann::json;

static bool endsWith(const std::string& s, const std::string& end) {
    if (s.size() < end.size()) return false;
    for (size_t i = 0; i < end.size(); i++) {
        if (std::tolower(static_cast<unsigned char>(s[s.size() - end.size() + i])) != end[i]) {
            return false;
        }
    }
    return true;
}

// Read the cases of one file into `cases`. Lines or files that cannot be
// read are reported in `problems`. Returns false if the file cannot be opened
// or has an unknown ending.
static bool readCases(const std::string& path, std::vector<json>& cases,
                      std::vector<std::string>& problems) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "Error: cannot open " << path << "\n";
        return false;
    }
    if (endsWith(path, ".jsonl")) {
        std::string line;
        size_t number = 0;
        while (std::getline(in, line)) {
            number++;
            if (line.find_first_not_of(" \t\r") == std::string::npos) continue;   // empty line
            json c = json::parse(line, nullptr, false);
            if (c.is_discarded()) {
                problems.push_back(path + " line " + std::to_string(number) + ": not valid JSON");
                continue;
            }
            cases.push_back(std::move(c));
        }
        return true;
    }
    std::stringstream all;
    all << in.rdbuf();
    if (endsWith(path, ".json")) {
        json j = json::parse(all.str(), nullptr, false);
        if (j.is_discarded()) {
            problems.push_back(path + ": not valid JSON");
        } else if (j.is_array()) {
            for (json& c : j) cases.push_back(std::move(c));
        } else {
            cases.push_back(std::move(j));
        }
        return true;
    }
    if (endsWith(path, ".txt")) {
        json c = caseFromText(all.str());
        if (c.empty()) problems.push_back(path + ": the file is empty");
        else cases.push_back(std::move(c));
        return true;
    }
    std::cerr << "Error: " << path << ": use a .jsonl, .json or .txt file\n";
    return false;
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: add_cases <index folder> <file.jsonl|file.json|file.txt> [more files ...]\n";
        return 1;
    }
    const std::string indexDir = argv[1];

    std::vector<json> cases;
    std::vector<std::string> problems;
    for (int i = 2; i < argc; i++) {
        if (!readCases(argv[i], cases, problems)) return 1;
    }

    auto start = std::chrono::steady_clock::now();
    SearchEngine engine;
    std::string error;
    if (!engine.open(indexDir, error)) {
        std::cerr << "Error: " << error << "\n";
        return 1;
    }
    double openMs = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - start).count();
    std::cout << "index: " << engine.docs().size() << " cases (" << engine.addedCases()
              << " of them added earlier), " << engine.lexicon().size() << " words, opened in "
              << std::fixed << std::setprecision(0) << openMs << " ms\n";

    AddResult result;
    if (!engine.addCases(cases, result, error)) {
        std::cerr << "Error: " << error << " (nothing was added)\n";
        return 1;
    }
    double totalMs = std::chrono::duration<double, std::milli>(
                         std::chrono::steady_clock::now() - start).count();

    for (const std::string& p : problems) std::cout << "skipped " << p << "\n";
    for (const std::string& s : result.skipped) std::cout << "skipped " << s << "\n";
    if (result.added == 0) {
        std::cout << "no case added\n";
        return problems.empty() && result.skipped.empty() ? 0 : 1;
    }
    std::cout << "added " << result.added << " cases (docIDs " << result.firstDocID << " ... "
              << result.firstDocID + result.added - 1 << "), " << result.newWords
              << " new words\n";
    std::cout << "index now: " << engine.docs().size() << " cases, " << engine.lexicon().size()
              << " words\n";
    std::cout << "time: " << std::setprecision(1) << result.milliseconds
              << " ms to add, " << totalMs << " ms with opening the index"
              << (totalMs < 60000 ? "  (under 1 minute)" : "  (OVER 1 minute)") << "\n";
    return 0;
}
