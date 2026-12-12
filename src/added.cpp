// ---------------------------------------------------------------
// added.cpp
//
// The added barrel: word lists of cases added after build_index
// (see added.h for the idea and the file layout).
// ---------------------------------------------------------------

#include "added.h"

#include <filesystem>
#include <fstream>

#include "binary_io.h"

namespace fs = std::filesystem;

std::string addedBarrelPath(const std::string& dir) { return dir + "/added.bin"; }

void AddedBarrel::reset(uint32_t baseDocs, uint32_t baseWords) {
    baseDocs_ = baseDocs;
    baseWords_ = baseWords;
    numDocs_ = 0;
    lists_.clear();
}

bool AddedBarrel::load(const std::string& dir, uint32_t totalDocs, uint32_t baseWords,
                       std::string& error) {
    reset(totalDocs, baseWords);
    const std::string path = addedBarrelPath(dir);
    if (!fs::exists(path)) return true;   // nothing added yet

    std::ifstream in(path, std::ios::binary);
    uint32_t magic = 0, baseDocs = 0, fileWords = 0, added = 0, numLists = 0;
    if (!in || !readU32(in, magic) || magic != ADDED_MAGIC || !readU32(in, baseDocs) ||
        !readU32(in, fileWords) || !readU32(in, added) || !readU32(in, numLists)) {
        error = path + " is not an added barrel";
        return false;
    }
    if (fileWords != baseWords || uint64_t(baseDocs) + added != totalDocs) {
        error = path + " was made for another index (run build_index again, or remove it)";
        return false;
    }
    reset(baseDocs, baseWords);
    uint32_t previous = 0;
    for (uint32_t i = 0; i < numLists; i++) {
        PostingList list;
        if (!readPostingList(in, list) || list.docs.empty() || (i > 0 && list.wordID <= previous)) {
            error = path + " is broken (list " + std::to_string(i) + ")";
            reset(totalDocs, baseWords);
            return false;
        }
        // Every case in the list must be an added case, in docID order.
        for (size_t d = 0; d < list.docs.size(); d++) {
            uint32_t docID = list.docs[d].docID;
            if (docID < baseDocs || docID >= baseDocs + added ||
                (d > 0 && docID <= list.docs[d - 1].docID)) {
                error = path + " is broken (docID " + std::to_string(docID) + ")";
                reset(totalDocs, baseWords);
                return false;
            }
        }
        previous = list.wordID;
        lists_.emplace(list.wordID, std::move(list));
    }
    numDocs_ = added;
    return true;
}

bool AddedBarrel::save(const std::string& dir, std::string& error) const {
    const std::string path = addedBarrelPath(dir), tmp = path + ".tmp";
    if (!write(tmp, error)) return false;
    std::error_code ec;
    fs::rename(tmp, path, ec);   // replaces the old added.bin in one step
    if (ec) {
        error = "could not replace " + path + ": " + ec.message();
        return false;
    }
    return true;
}

bool AddedBarrel::write(const std::string& path, std::string& error) const {
    {
        std::ofstream out(path, std::ios::binary);
        if (!out) {
            error = "cannot create " + path;
            return false;
        }
        writeU32(out, ADDED_MAGIC);
        writeU32(out, baseDocs_);
        writeU32(out, baseWords_);
        writeU32(out, numDocs_);
        writeU32(out, static_cast<uint32_t>(lists_.size()));
        for (const auto& entry : lists_) {             // std::map: in wordID order
            const PostingList& list = entry.second;
            writeU32(out, list.wordID);
            writeU32(out, static_cast<uint32_t>(list.docs.size()));
            for (const Posting& p : list.docs) {
                writeU32(out, p.docID);
                writeU32(out, static_cast<uint32_t>(p.hits.size()));
                for (uint32_t hit : p.hits) writeU32(out, hit);
            }
        }
        if (!out) {
            error = "could not write " + path;
            return false;
        }
    }
    return true;
}

bool AddedBarrel::add(const ForwardDoc& record) {
    if (record.docID != baseDocs_ + numDocs_) return false;   // must be the next docID
    for (const ForwardEntry& e : record.words) {
        PostingList& list = lists_[e.wordID];
        list.wordID = e.wordID;
        Posting p;
        p.docID = record.docID;
        p.hits = e.hits;
        list.docs.push_back(std::move(p));
    }
    numDocs_++;
    return true;
}

const PostingList* AddedBarrel::find(uint32_t wordID) const {
    auto found = lists_.find(wordID);
    return found == lists_.end() ? nullptr : &found->second;
}
