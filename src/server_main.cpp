// ---------------------------------------------------------------
// server_main.cpp
//
// Web server for the search engine (cpp-httplib, third_party/httplib.h).
// The index is loaded ONCE when the server starts; every request then
// only uses what is already in memory. It also serves the web page (web/).
//
// Usage:
//   server <index folder> [port] [cases.jsonl] [web folder]
//     port         default 8080, or the PORT environment variable (Render)
//     cases.jsonl  default data/cases.jsonl (for snippets and full cases)
//     web folder   default web
//   e.g. server index_sample 8080 sample/sample.jsonl
//        server index
//
// Endpoints (all answer JSON):
//   GET /api/health     is the server up, how big is the loaded index
//   GET /api/suggest    ?q=typed text  ->  ways to finish its last word, each with
//                       its df; optional &k=N (1-50, default 10) suggestions
//   GET /api/stats      numbers about the index (cases, words, years)
//   GET /api/search     ?q=query  ->  the cases with every word, best first
//                       optional &n=N (1-50, default 10) results per page
//                       (&size=N is the same), &page=P (1-1000), &semantic=1
//                       each result has a text snippet with the query words marked
//   GET /api/case/<docID>  the full text of one case (built or added)
//   POST /api/add       add cases (JSON or plain text); they can be searched at once.
//                       Only from localhost, or with the ADD_TOKEN environment
//                       variable set: with the header X-Add-Token: <token>.
// A wrong request (q too long, bad k, n, size or page) gets status 400 and {"error": "..."}.
// ---------------------------------------------------------------

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <mutex>
#include <shared_mutex>
#include <set>
#include <string>
#include <vector>

#include "httplib.h"
#include "json.hpp"
#include "indexer.h"   // caseFromText (plain-text cases for /api/add)
#include "search.h"

using json = nlohmann::json;

// Longest text accepted in ?q= (a search box never needs more).
const size_t MAX_QUERY_LENGTH = 200;
// Most suggestions one request may ask for with ?k=.
const long MAX_SUGGESTIONS = 50;
// Search results: default and most one request may ask for with ?n=.
const size_t DEFAULT_RESULTS = 10;
const long MAX_RESULTS = 50;
// Biggest body /api/add accepts (one request; larger files: build/add_cases).
const size_t MAX_ADD_BYTES = 20u << 20;   // 20 MB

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


// ---------------------------------------------------------------
// Helpers for search results and full cases
// ---------------------------------------------------------------

static std::string getString(const json& obj, const char* key) {
    if (obj.is_object() && obj.contains(key) && obj[key].is_string()) return obj[key].get<std::string>();
    return "";
}

// Read the JSON of one case straight from its .jsonl file (the document index
// knows where its line starts and how long it is): cases.jsonl for built
// cases, <index>/added.jsonl for cases added with add_cases or /api/add.
static bool readCase(const std::string& path, const DocInfo& info, json& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in || info.length == 0) return false;
    std::string line(info.length, '\0');
    in.seekg(static_cast<std::streamoff>(info.offset));
    if (!in.read(&line[0], info.length)) return false;
    out = json::parse(line, nullptr, false);
    if (out.is_discarded()) return false;
    // The case must be the one the index means (a wrong cases.jsonl, e.g. the
    // full file with the sample index, would otherwise show other cases).
    // A plain-text case has no CAP id (0 in the document index), so the title
    // is compared too (taken the same way as DocIndex::add does).
    uint64_t id = out.contains("id") && out["id"].is_number_integer() ? out["id"].get<uint64_t>() : 0;
    std::string title = getString(out, "name_abbreviation");
    if (title.empty()) title = getString(out, "name");
    return id == info.capId && title == info.title;
}

// All searchable text of a case: head matter, then every opinion.
static std::string caseText(const json& c) {
    if (!c.contains("casebody") || !c["casebody"].is_object()) return "";
    const json& body = c["casebody"];
    std::string text = getString(body, "head_matter");
    if (body.contains("opinions") && body["opinions"].is_array()) {
        for (const json& op : body["opinions"]) text += "\n" + getString(op, "text");
    }
    return text;
}

static std::string escapeHtml(const std::string& s) {
    std::string out;
    for (char ch : s) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\n': case '\r': case '\t': out += ' '; break;
            default: out += ch;
        }
    }
    return out;
}

// A short piece of the case text (about 32 words) where the most different
// query words appear close together, with <mark> around them (everything
// else is HTML-escaped).
static std::string makeSnippet(const std::string& text, const std::vector<std::string>& words) {
    struct Span { size_t start, end; bool match; std::string word; };
    std::vector<Span> spans;
    for (size_t i = 0; i < text.size();) {
        if (!std::isalnum(static_cast<unsigned char>(text[i]))) { i++; continue; }
        size_t j = i;
        std::string norm;
        while (j < text.size() && std::isalnum(static_cast<unsigned char>(text[j]))) {
            norm += static_cast<char>(std::tolower(static_cast<unsigned char>(text[j])));
            j++;
        }
        bool match = std::find(words.begin(), words.end(), norm) != words.end();
        spans.push_back({i, j, match, norm});
        i = j;
    }
    if (spans.empty()) return "";

    const size_t WINDOW = 32;
    size_t bestStart = 0, bestDistinct = 0, bestTotal = 0;
    for (size_t i = 0; i < spans.size(); i++) {
        if (!spans[i].match) continue;
        std::set<std::string> distinct;
        size_t total = 0;
        for (size_t k = i; k < spans.size() && k < i + WINDOW; k++) {
            if (spans[k].match) { distinct.insert(spans[k].word); total++; }
        }
        if (distinct.size() > bestDistinct || (distinct.size() == bestDistinct && total > bestTotal)) {
            bestDistinct = distinct.size();
            bestTotal = total;
            bestStart = i;
        }
    }
    size_t first = bestStart >= 8 ? bestStart - 8 : 0;
    size_t last = std::min(spans.size(), first + WINDOW) - 1;

    std::string out = first > 0 ? "… " : "";
    size_t pos = spans[first].start;
    for (size_t k = first; k <= last; k++) {
        out += escapeHtml(text.substr(pos, spans[k].start - pos));
        std::string w = escapeHtml(text.substr(spans[k].start, spans[k].end - spans[k].start));
        out += spans[k].match ? "<mark>" + w + "</mark>" : w;
        pos = spans[k].end;
    }
    if (last + 1 < spans.size()) out += " …";
    std::string clean;                       // collapse runs of spaces
    for (char ch : out) {
        if (ch == ' ' && !clean.empty() && clean.back() == ' ') continue;
        clean += ch;
    }
    return clean;
}


int main(int argc, char* argv[]) {
    if (argc < 2 || argc > 5) {
        std::cerr << "Usage: server <index folder> [port] [cases.jsonl] [web folder]\n";
        return 1;
    }
    const std::string indexDir = argv[1];
    const std::string casesPath = argc > 3 ? argv[3] : "data/cases.jsonl";
    const std::string webDir = argc > 4 ? argv[4] : "web";
    const char* portText = argc > 2 ? argv[2] : std::getenv("PORT");
    int port = 8080;
    if (portText) {
        char* end = nullptr;
        long p = std::strtol(portText, &end, 10);
        if (*portText == '\0' || *end != '\0' || p < 1 || p > 65535) {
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
              << " words in " << static_cast<long>(loadMs) << " ms; lists of the "
              << engine.hotWords() << " most common words in RAM ("
              << engine.hotBytes() / (1024 * 1024) << " MB)\n";

    httplib::Server server;

    // Adding cases (/api/add) replaces the lexicon, the document index and the
    // trie, which every other request reads. So every request holds indexLock:
    // shared (many at once) to read, alone (unique) to add.
    std::shared_mutex indexLock;

    server.Get("/api/health", [&](const httplib::Request&, httplib::Response& res) {
        std::shared_lock<std::shared_mutex> reading(indexLock);
        sendJson(res, {{"status", "ok"},
                       {"cases", engine.docs().size()},
                       {"words", engine.lexicon().size()},
                       {"loadMs", loadMs}});
    });


    // ----- the endpoints used by the web page -----

    const bool haveCases = static_cast<bool>(std::ifstream(casesPath));
    if (!haveCases) {
        std::cout << "note: " << casesPath << " not found, results have no snippets and "
                  << "/api/case is off (except for added cases)\n";
    }
    // The text of one case: built cases are in cases.jsonl, added ones in
    // <index>/added.jsonl (SearchEngine::addCases writes it).
    const std::string addedPath = indexDir + "/added.jsonl";
    auto caseJson = [&](uint32_t docID, json& c) {
        const DocInfo& d = engine.docs().get(docID);
        if (engine.isAdded(docID)) return readCase(addedPath, d, c);
        return haveCases && readCase(casesPath, d, c);
    };
    uint32_t firstYear = 0, lastYear = 0;
    for (uint32_t d = 0; d < engine.docs().size(); d++) {
        uint32_t y = engine.docs().get(d).date / 10000;
        if (y == 0) continue;
        if (firstYear == 0 || y < firstYear) firstYear = y;
        lastYear = std::max(lastYear, y);
    }
    // search() reads the barrels through one file reader, so only one search
    // runs at a time (complete() only reads memory and needs no lock).
    std::mutex searchLock;

    server.Get("/api/stats", [&](const httplib::Request&, httplib::Response& res) {
        std::shared_lock<std::shared_mutex> reading(indexLock);
        sendJson(res, {{"cases", engine.docs().size()}, {"words", engine.lexicon().size()},
                       {"firstYear", firstYear}, {"lastYear", lastYear},
                       {"semantic", engine.hasVectors()}});
    });

    // Autocomplete: ways to finish the last word of what is typed, the most
    // frequent first, each with the number of cases that contain it (df).
    // The last word is found by SearchEngine::suggestLastWord(), the same rule as
    // complete(): "breach of con", "breach-con" and "contract,con" all complete "con".
    //   GET /api/suggest?q=negl&k=2
    //   -> {"prefix":"negl","suggestions":[{"word":"neglect","df":28},...],"ms":0.01}
    // It only reads the trie, so it needs no lock and never waits for a search.
    server.Get("/api/suggest", [&](const httplib::Request& req, httplib::Response& res) {
        const std::string typed = req.get_param_value("q");
        if (typed.size() > MAX_QUERY_LENGTH) {
            sendError(res, 400, "q is longer than " + std::to_string(MAX_QUERY_LENGTH) + " characters");
            return;
        }
        size_t k = 0;
        if (!readCount(req, "k", TRIE_TOP_K, MAX_SUGGESTIONS, k)) {
            sendError(res, 400, "k must be a whole number from 1 to " + std::to_string(MAX_SUGGESTIONS));
            return;
        }
        // The trie gives each word with its df, so no second lexicon lookup is needed.
        std::shared_lock<std::shared_mutex> reading(indexLock);
        auto t0 = std::chrono::steady_clock::now();
        size_t lastStart = 0;
        std::vector<Suggestion> found = engine.suggestLastWord(typed, k, lastStart);
        double ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0).count();
        json suggestions = json::array();
        for (const Suggestion& s : found) {
            suggestions.push_back({{"word", s.word}, {"df", s.df}});
        }
        std::string prefix = typed.substr(lastStart);   // lowercase, like the words
        for (char& ch : prefix) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        sendJson(res, {{"prefix", prefix}, {"suggestions", suggestions}, {"ms", ms}});
    });

    // Search: the cases that contain every word of the query, best first.
    //   GET /api/search?q=breach of contract&n=10&page=1&semantic=1
    //   -> {"query":..., "words":[...], "unknownWords":[...], "totalMatches":3351, "ms":46.3,
    //       "page":1, "size":10, "semantic":false, "added":[...],
    //       "results":[{"rank":1,"docID":48692,"title":...,"citation":...,
    //                   "date":"2008-03-13","court":"Supreme","score":40.91,"snippet":"..."}, ...]}
    // ("unknown" and "total" repeat unknownWords and totalMatches for the web page.)
    // search() is not const: it reads the barrel files through the engine's
    // own state, so only one search runs at a time (searchLock).
    server.Get("/api/search", [&](const httplib::Request& req, httplib::Response& res) {
        const std::string query = req.get_param_value("q");   // "" if q is missing
        if (query.size() > MAX_QUERY_LENGTH) {
            sendError(res, 400, "q is longer than " + std::to_string(MAX_QUERY_LENGTH) + " characters");
            return;
        }
        size_t n = 0, page = 0;
        const char* sizeName = req.has_param("n") ? "n" : "size";
        if (!readCount(req, sizeName, DEFAULT_RESULTS, MAX_RESULTS, n)) {
            sendError(res, 400, std::string(sizeName) + " must be a whole number from 1 to " +
                                    std::to_string(MAX_RESULTS));
            return;
        }
        if (!readCount(req, "page", 1, 1000, page)) {
            sendError(res, 400, "page must be a whole number from 1 to 1000");
            return;
        }
        const bool semantic = req.get_param_value("semantic") == "1";
        std::shared_lock<std::shared_mutex> reading(indexLock);   // until the answer is built
        SearchResults r;
        {
            std::lock_guard<std::mutex> guard(searchLock);
            r = engine.search(query, page * n, semantic);
        }
        std::vector<std::string> markWords = r.words;      // words to highlight in snippets
        json added = json::array();
        for (const AddedWord& a : r.addedWords) {
            markWords.push_back(a.word);
            added.push_back({{"word", a.word}, {"forWord", a.forWord}, {"similarity", a.similarity}});
        }
        json results = json::array();
        for (size_t i = (page - 1) * n; i < r.top.size(); i++) {
            const SearchHit& hit = r.top[i];
            const DocInfo& d = engine.docs().get(hit.docID);   // only read, safe without the lock
            json c;
            std::string snippet = caseJson(hit.docID, c) ? makeSnippet(caseText(c), markWords) : "";
            results.push_back({{"rank", i + 1},
                               {"docID", hit.docID},
                               {"title", d.title},
                               {"citation", d.citation},
                               {"date", formatDate(d.date)},
                               {"court", courtName(d.court)},
                               {"score", std::round(hit.score * 100) / 100},   // 2 decimals
                               {"snippet", snippet}});
        }
        sendJson(res, {{"query", query},
                       {"words", r.words},
                       {"unknownWords", r.unknownWords},
                       {"unknown", r.unknownWords},
                       {"totalMatches", r.totalMatches},
                       {"total", r.totalMatches},
                       {"ms", r.milliseconds},
                       {"page", page},
                       {"size", n},
                       {"semantic", r.semantic},
                       {"added", added},
                       {"results", results}});
    });

    //   GET /api/case/6953
    server.Get(R"(/api/case/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
        unsigned long id = std::strtoul(req.matches[1].str().c_str(), nullptr, 10);
        std::shared_lock<std::shared_mutex> reading(indexLock);
        if (id >= engine.docs().size()) {
            sendError(res, 404, "no case with this docID");
            return;
        }
        const DocInfo& d = engine.docs().get(static_cast<uint32_t>(id));
        json c;
        if (!caseJson(static_cast<uint32_t>(id), c)) {
            sendError(res, 503, "the case text is not available on this server");
            return;
        }
        const json body = c.contains("casebody") && c["casebody"].is_object() ? c["casebody"] : json::object();
        json opinions = json::array();
        if (body.contains("opinions") && body["opinions"].is_array()) {
            for (const json& op : body["opinions"]) {
                opinions.push_back({{"type", getString(op, "type")},
                                    {"author", getString(op, "author")},
                                    {"text", getString(op, "text")}});
            }
        }
        sendJson(res, {{"docID", id}, {"title", d.title}, {"name", getString(c, "name")},
                       {"citation", d.citation}, {"date", formatDate(d.date)},
                       {"court", courtName(d.court)}, {"pagerank", d.pagerank},
                       {"wordCount", d.wordCount}, {"headMatter", getString(body, "head_matter")},
                       {"opinions", opinions}});
    });

    // Add new cases to the index; they can be searched at once.
    //   POST /api/add   Content-Type: application/json  -> one case object or an array of cases
    //                   Content-Type: text/plain        -> one plain-text case (caseFromText)
    //   -> {"added":1,"firstDocID":54359,"newWords":3,"skipped":[...],"cases":54360,"ms":420.5}
    // Who may add: with the ADD_TOKEN environment variable set, a request must
    // send it in the X-Add-Token header; without it, only this computer
    // (localhost) may add. A public server must not let anyone write to it.
    const char* tokenText = std::getenv("ADD_TOKEN");
    const std::string addToken = tokenText ? tokenText : "";
    server.set_payload_max_length(MAX_ADD_BYTES);
    server.Post("/api/add", [&](const httplib::Request& req, httplib::Response& res) {
        if (!addToken.empty() ? req.get_header_value("X-Add-Token") != addToken
                              : (req.remote_addr != "127.0.0.1" && req.remote_addr != "::1")) {
            sendError(res, 403, addToken.empty()
                                    ? "adding cases is only allowed from this computer (or set ADD_TOKEN)"
                                    : "wrong or missing X-Add-Token header");
            return;
        }
        const std::string type = req.get_header_value("Content-Type");
        std::vector<json> cases;
        if (type.find("application/json") == 0) {
            json body = json::parse(req.body, nullptr, false);
            if (body.is_discarded()) {
                sendError(res, 400, "the body is not valid JSON");
                return;
            }
            if (body.is_array()) {
                for (json& c : body) cases.push_back(std::move(c));
            } else {
                cases.push_back(std::move(body));
            }
        } else if (type.find("text/plain") == 0) {
            json c = caseFromText(req.body);
            if (c.empty()) {
                sendError(res, 400, "the text is empty");
                return;
            }
            cases.push_back(std::move(c));
        } else {
            sendError(res, 415, "send Content-Type application/json or text/plain");
            return;
        }
        if (cases.empty()) {
            sendError(res, 400, "no cases in the body");
            return;
        }

        AddResult r;
        std::string error;
        std::unique_lock<std::shared_mutex> writing(indexLock);   // no other request meanwhile
        if (!engine.addCases(cases, r, error)) {
            sendError(res, 500, error + " (nothing was added)");
            return;
        }
        for (uint32_t d = r.firstDocID; d < engine.docs().size(); d++) {   // years for /api/stats
            uint32_t y = engine.docs().get(d).date / 10000;
            if (y == 0) continue;
            if (firstYear == 0 || y < firstYear) firstYear = y;
            lastYear = std::max(lastYear, y);
        }
        sendJson(res, {{"added", r.added},
                       {"firstDocID", r.firstDocID},
                       {"newWords", r.newWords},
                       {"skipped", r.skipped},
                       {"cases", engine.docs().size()},
                       {"ms", r.milliseconds}});
    });

    // The web page itself (index.html, assets/) at "/".
    if (!server.set_mount_point("/", webDir)) {
        std::cout << "note: web folder " << webDir << " not found, only the API is served\n";
    }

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
