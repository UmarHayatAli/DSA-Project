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
// ---------------------------------------------------------------

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

#include "httplib.h"
#include "json.hpp"
#include "search.h"

using json = nlohmann::json;

static void sendJson(httplib::Response& res, const json& body, int status = 200) {
    res.status = status;
    res.set_content(body.dump(), "application/json; charset=utf-8");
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

    std::cout << "listening on http://localhost:" << port << "  (Ctrl+C stops)" << std::endl;
    if (!server.listen("0.0.0.0", port)) {
        std::cerr << "Error: cannot listen on port " << port << " (already in use?)\n";
        return 1;
    }
    return 0;
}
