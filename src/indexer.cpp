// ---------------------------------------------------------------
// indexer.cpp
//
// Indexes one case (see indexer.h).
// ---------------------------------------------------------------

#include "indexer.h"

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
