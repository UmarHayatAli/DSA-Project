// ---------------------------------------------------------------
// indexer.cpp
//
// Indexes one case (see indexer.h).
// ---------------------------------------------------------------

#include "indexer.h"

#include <cctype>

using json = nlohmann::json;

size_t tokenizeCase(const json& c, std::vector<Token>& tokens) {
    tokens.clear();
    uint32_t position = 0;

    if (c.contains("name") && c["name"].is_string()) {
        tokenize(c["name"].get_ref<const std::string&>(), position, tokens);
    }
    size_t titleTokens = tokens.size();
    if (!c.contains("casebody") || !c["casebody"].is_object()) return titleTokens;
    const json& body = c["casebody"];

    if (body.contains("head_matter") && body["head_matter"].is_string()) {
        tokenize(body["head_matter"].get_ref<const std::string&>(), position, tokens);
    }
    if (body.contains("opinions") && body["opinions"].is_array()) {
        for (const json& opinion : body["opinions"]) {
            if (opinion.contains("text") && opinion["text"].is_string()) {
                tokenize(opinion["text"].get_ref<const std::string&>(), position, tokens);
            }
        }
    }
    return titleTokens;
}

uint32_t indexCase(const json& c, uint64_t offset, uint32_t length, DocIndex& docs,
                   Lexicon& lex, std::vector<Token>& tokens, std::vector<uint32_t>& wordIDs,
                   ForwardDoc& record) {
    // Document index: this gives the case its docID.
    uint32_t docID = docs.add(c, offset, length);

    // Clean the text into words and record every word in the lexicon.
    size_t titleTokens = tokenizeCase(c, tokens);
    wordIDs.resize(tokens.size());
    for (size_t i = 0; i < tokens.size(); i++) {
        wordIDs[i] = lex.addOccurrence(tokens[i].word, docID);
    }

    // Group the case's words by wordID (its forward-index record).
    buildForwardDoc(docID, tokens, wordIDs, titleTokens, record);
    return docID;
}

// Remove spaces, tabs and '\r' at both ends.
static std::string trim(const std::string& s) {
    const char* space = " \t\r\n";
    size_t a = s.find_first_not_of(space);
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(space);
    return s.substr(a, b - a + 1);
}

// If `line` starts with `key` (e.g. "Date:"), ignoring capitals, put the rest in `value`.
static bool field(const std::string& line, const std::string& key, std::string& value) {
    if (line.size() < key.size()) return false;
    for (size_t i = 0; i < key.size(); i++) {
        if (std::tolower(static_cast<unsigned char>(line[i])) !=
            std::tolower(static_cast<unsigned char>(key[i]))) {
            return false;
        }
    }
    value = trim(line.substr(key.size()));
    return true;
}

json caseFromText(const std::string& text) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }

    size_t i = 0;
    while (i < lines.size() && trim(lines[i]).empty()) i++;
    if (i == lines.size()) return json::object();   // no text at all
    std::string title = trim(lines[i++]);
    if (title.size() > MAX_TEXT_TITLE) title = title.substr(0, MAX_TEXT_TITLE);

    json c = {{"name", title}, {"name_abbreviation", title}};
    // Optional "Date:" / "Court:" lines right after the title.
    std::string value;
    for (; i < lines.size(); i++) {
        std::string line = trim(lines[i]);
        if (field(line, "Date:", value)) c["decision_date"] = value;
        else if (field(line, "Court:", value)) c["court"] = {{"name", value}};
        else break;
    }
    std::string body;
    for (; i < lines.size(); i++) {
        body += lines[i];
        if (i + 1 < lines.size()) body += '\n';
    }
    c["casebody"] = {{"opinions", json::array({{{"text", trim(body)}}})}};
    return c;
}
