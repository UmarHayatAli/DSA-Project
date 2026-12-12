// ---------------------------------------------------------------
// server_main.cpp
//
// Web server for the search engine (cpp-httplib, third_party/httplib.h).
// The index is loaded ONCE when the server starts; every request then
// only uses what is already in memory.
//
// Usage:
//   server <index folder> [port]        default port 8080
//   e.g. server index_sample
//        server index 8080
//
// Endpoints (all answer JSON):
//   GET /api/health     is the server up, how big is the loaded index
//   GET /api/complete   ?q=typed text  ->  ways to finish its last word
//                       optional &k=N (1-50, default 10) suggestions
// A wrong request (q too long, bad k) gets status 400 and {"error": "..."}.
//   GET /api/search     ?q=query  ->  the cases with every word, best first
//                       optional &n=N (1-50, default 10) results
//                       (q too long or bad n: status 400, like /api/complete)
// ---------------------------------------------------------------

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <string>

#include "httplib.h"
#include "json.hpp"
#include "search.h"

using json = nlohmann::json;

// Longest text accepted in ?q= (a search box never needs more).
const size_t MAX_QUERY_LENGTH = 200;
// Most suggestions one request may ask for with ?k=.
const long MAX_SUGGESTIONS = 50;
// Search results: default and most one request may ask for with ?n=.
const size_t DEFAULT_RESULTS = 10;
const long MAX_RESULTS = 50;

static void sendJson(httplib::Response& res, const json& body, int status = 200) {
    res.status = status;
    // error_handler_t::replace: text that is not valid UTF-8 (anyone can send
    // any bytes in a URL) is written with U+FFFD instead of throwing.
    res.set_content(body.dump(-1, ' ', false, json::error_handler_t::replace),
                    "application/json; charset=utf-8");
}

// Decision date YYYYMMDD -> "YYYY-MM-DD" (missing parts stay 00, as in search_main).
static std::string formatDate(uint32_t date) {
    if (date == 0) return "";
    char text[16];
    std::snprintf(text, sizeof(text), "%04u-%02u-%02u", date / 10000, date / 100 % 100, date % 100);
    return text;
}

static void sendError(httplib::Response& res, int status, const std::string& message) {
    sendJson(res, {{"error", message}}, status);
}

// Reads the parameter `name` (e.g. ?k=5) as a whole number from 1 to `max`;
// `count` = `defaultValue` if it is not given. Returns false if it is given
// but not such a number.
static bool readCount(const httplib::Request& req, const char* name, size_t defaultValue,
                      long max, size_t& count) {
    count = defaultValue;
    if (!req.has_param(name)) return true;
    const std::string text = req.get_param_value(name);
    char* end = nullptr;
    long value = std::strtol(text.c_str(), &end, 10);
    if (text.empty() || *end != '\0' || value < 1 || value > max) return false;
    count = static_cast<size_t>(value);
    return true;
}

int main(int argc, char* argv[]) {
    if (argc < 2 || argc > 3) {
        std::cerr << "Usage: server <index folder> [port]\n";
        return 1;
    }
    const std::string indexDir = argv[1];
    int port = 8080;
    if (argc == 3) {
        char* end = nullptr;
        long p = std::strtol(argv[2], &end, 10);
        if (*argv[2] == '\0' || *end != '\0' || p < 1 || p > 65535) {
            std::cerr << "Error: port must be a number from 1 to 65535\n";
            return 1;
        }
        port = static_cast<int>(p);
    }

    auto start = std::chrono::steady_clock::now();
    SearchEngine engine;
    std::string error;
    if (!engine.open(indexDir, error)) {
        std::cerr << "Error: " << error << "\n";
        return 1;
    }
    const double loadMs = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - start).count();
    std::cout << "loaded " << engine.docs().size() << " cases, " << engine.lexicon().size()
              << " words in " << static_cast<long>(loadMs) << " ms\n";

    httplib::Server server;

    server.Get("/api/health", [&](const httplib::Request&, httplib::Response& res) {
        sendJson(res, {{"status", "ok"},
                       {"cases", engine.docs().size()},
                       {"words", engine.lexicon().size()},
                       {"loadMs", loadMs}});
    });

    // Autocomplete: finishes the last word of what is typed in the search box.
    //   GET /api/complete?q=breach of con
    //   -> {"query":"breach of con","suggestions":["breach of contract",...],"ms":0.01}
    // complete() is const and only reads the trie, so requests on several
    // server threads can call it at the same time.
    server.Get("/api/complete", [&](const httplib::Request& req, httplib::Response& res) {
        const std::string typed = req.get_param_value("q");   // "" if q is missing
        if (typed.size() > MAX_QUERY_LENGTH) {
            sendError(res, 400, "q is longer than " + std::to_string(MAX_QUERY_LENGTH) + " characters");
            return;
        }
        size_t k = 0;
        if (!readCount(req, "k", TRIE_TOP_K, MAX_SUGGESTIONS, k)) {
            sendError(res, 400, "k must be a whole number from 1 to " + std::to_string(MAX_SUGGESTIONS));
            return;
        }
        auto t0 = std::chrono::steady_clock::now();
        std::vector<std::string> suggestions = engine.complete(typed, k);
        double ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0).count();
        sendJson(res, {{"query", typed}, {"suggestions", suggestions}, {"ms", ms}});
    });

    // Search: the cases that contain every word of the query, best first.
    //   GET /api/search?q=breach of contract
    //   -> {"query":..., "words":[...], "unknownWords":[...], "totalMatches":3351,
    //       "ms":46.3, "results":[{"rank":1,"docID":48692,"title":...,"citation":...,
    //                              "date":"2008-03-13","court":"Supreme","score":40.91}, ...]}
    // search() is not const: it reads the barrel files through the engine's
    // own state, so only one search runs at a time (searchLock).
    std::mutex searchLock;
    server.Get("/api/search", [&](const httplib::Request& req, httplib::Response& res) {
        const std::string query = req.get_param_value("q");   // "" if q is missing
        if (query.size() > MAX_QUERY_LENGTH) {
            sendError(res, 400, "q is longer than " + std::to_string(MAX_QUERY_LENGTH) + " characters");
            return;
        }
        size_t n = 0;
        if (!readCount(req, "n", DEFAULT_RESULTS, MAX_RESULTS, n)) {
            sendError(res, 400, "n must be a whole number from 1 to " + std::to_string(MAX_RESULTS));
            return;
        }
        SearchResults r;
        {
            std::lock_guard<std::mutex> guard(searchLock);
            r = engine.search(query, n);
        }
        json results = json::array();
        for (size_t i = 0; i < r.top.size(); i++) {
            const SearchHit& hit = r.top[i];
            const DocInfo& d = engine.docs().get(hit.docID);   // only read, safe without the lock
            results.push_back({{"rank", i + 1},
                               {"docID", hit.docID},
                               {"title", d.title},
                               {"citation", d.citation},
                               {"date", formatDate(d.date)},
                               {"court", courtName(d.court)},
                               {"score", std::round(hit.score * 100) / 100}});   // 2 decimals
        }
        sendJson(res, {{"query", query},
                       {"words", r.words},
                       {"unknownWords", r.unknownWords},
                       {"totalMatches", r.totalMatches},
                       {"ms", r.milliseconds},
                       {"results", results}});
    });

    // One line per request: status, path, time to answer.
    server.set_logger([](const httplib::Request& req, const httplib::Response& res) {
        std::cout << res.status << " " << req.method << " " << req.path;
        if (req.has_param("q")) std::cout << "  q=\"" << req.get_param_value("q") << "\"";
        std::cout << std::endl;
    });

    std::cout << "listening on http://localhost:" << port << "  (Ctrl+C stops)" << std::endl;
    if (!server.listen("0.0.0.0", port)) {
        std::cerr << "Error: cannot listen on port " << port << " (already in use?)\n";
        return 1;
    }
    return 0;
}
