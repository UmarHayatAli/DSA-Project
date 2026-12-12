// ---------------------------------------------------------------
// indexer.h
//
// The steps that index ONE case, shared by build_index (all cases, once)
// and by adding new cases later (added.h), so both clean and number the
// words in exactly the same way:
//
//   case JSON -> document index : gets the next docID, title, date, court, ...
//             -> tokenizer      : name + head matter + opinions into words
//             -> lexicon        : every word gets a wordID, df/cf go up
//             -> forward record : the case's words with their hits
//
// The lexicon and the document index can be loaded from disk first: known
// words keep their wordID (df/cf go up), new words get the next free wordID,
// and the new case gets the next free docID.
// ---------------------------------------------------------------
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "docindex.h"
#include "forward_index.h"
#include "json.hpp"
#include "lexicon.h"
#include "tokenizer.h"

// Tokenize the three indexed fields of one case, in this order:
//   name (full case name), head matter (headnotes/summary), every opinion text.
// Positions continue across the fields (tokenizer rule 8).
// Returns how many of the tokens come from the name (the case title);
// the forward index marks those hits as title hits.
size_t tokenizeCase(const nlohmann::json& c, std::vector<Token>& tokens);

// Index one case: add it to `docs` (offset/length = where its line is in its
// .jsonl file), record its words in `lex`, and build its forward record in
// `record`. `tokens` and `wordIDs` are work space (reused between cases to
// avoid allocations); afterwards they hold the case's tokens and wordIDs.
// Returns the new docID.
uint32_t indexCase(const nlohmann::json& c, uint64_t offset, uint32_t length, DocIndex& docs,
                   Lexicon& lex, std::vector<Token>& tokens, std::vector<uint32_t>& wordIDs,
                   ForwardDoc& record);

// Longest title taken from a plain-text case (longer first lines are cut).
const size_t MAX_TEXT_TITLE = 200;

// Turn a plain-text case into a case JSON that indexCase() understands:
//   the first non-empty line is the title (name), the rest is the opinion text.
//   An optional line "Date: YYYY-MM-DD" right after the title sets the
//   decision date; "Court: <name>" sets the court (e.g. "Arkansas Supreme Court").
// It has no CAP id (0), so it is never taken for a duplicate.
// Returns an empty object if the text has no non-empty line.
nlohmann::json caseFromText(const std::string& text);
