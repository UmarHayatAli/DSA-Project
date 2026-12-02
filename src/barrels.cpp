// ---------------------------------------------------------------
// barrels.cpp
//
// Builds the BARRELS from the inverted index (see barrels.h for the idea
// and the file layout).
// ---------------------------------------------------------------

#include "barrels.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

#include "binary_io.h"

namespace fs = std::filesystem;

static const uint32_t INVERTED_MAGIC = 0x49564E49;      // "INVI", see inverted_index.cpp
static const uint32_t INV_OFFSETS_MAGIC = 0x4F564E49;   // "INVO"
static const uint64_t COPY_BLOCK_BYTES = 4ull << 20;    // copy 4 MB at a time

std::string barrelPath(const std::string& dir, uint32_t barrel) {
    char name[32];
    std::snprintf(name, sizeof(name), "barrel_%03u.bin", static_cast<unsigned>(barrel));
    return dir + "/" + name;
}

std::string barrelTablePath(const std::string& dir) {
    return dir + "/barrels.bin";
}

// One barrel: words first ... last (inclusive).
struct BarrelRange {
    uint32_t first = 0;
    uint32_t last = 0;
};

// Remove barrel_*.bin files left over from an earlier build.
static void removeOldBarrels(const std::string& dir) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        std::string name = entry.path().filename().string();
        if (name.size() > 11 && name.compare(0, 7, "barrel_") == 0 &&
            name.compare(name.size() - 4, 4, ".bin") == 0) {
            fs::remove(entry.path(), ec);
        }
    }
}

bool buildBarrels(const std::string& invBin, const std::string& invOff, const std::string& outDir,
                  uint64_t targetBarrelBytes, BarrelBuildStats& stats, std::string& error) {
    stats = BarrelBuildStats();

    // 1. Load the offset table of the inverted index (8 bytes per word: small).
    std::ifstream offIn(invOff, std::ios::binary);
    uint32_t magic = 0, numWords = 0;
    if (!offIn || !readU32(offIn, magic) || magic != INV_OFFSETS_MAGIC ||
        !readU32(offIn, numWords)) {
        error = "cannot read " + invOff;
        return false;
    }
    std::vector<uint64_t> offsets(numWords + 1);
    for (uint32_t w = 0; w < numWords; w++) {
        if (!readU64(offIn, offsets[w])) {
            error = invOff + " ends too early";
            return false;
        }
    }

    // 2. Check the header of inverted.bin; the last list ends at the end of the file.
    std::ifstream in(invBin, std::ios::binary);
    uint32_t invWords = 0;
    if (!in || !readU32(in, magic) || magic != INVERTED_MAGIC || !readU32(in, invWords)) {
        error = "cannot read " + invBin;
        return false;
    }
    if (invWords != numWords) {
        error = invBin + " and " + invOff + " have a different number of words";
        return false;
    }
    std::error_code ec;
    uint64_t fileSize = fs::file_size(invBin, ec);
    if (ec) {
        error = "cannot get the size of " + invBin;
        return false;
    }
    offsets[numWords] = fileSize;
    uint64_t previous = 8;   // the first list starts right after the 8-byte header
    for (uint32_t w = 0; w <= numWords; w++) {
        // Lists are back to back: offsets never go down, and each list has at
        // least its 8-byte [wordID][numDocs] header.
        if (offsets[w] < previous || (w > 0 && offsets[w] - offsets[w - 1] < 8)) {
            error = invOff + " does not match " + invBin + " (bad offset of wordID " +
                    std::to_string(w) + ")";
            return false;
        }
        previous = offsets[w];
    }
    if (numWords > 0 && offsets[0] != 8) {
        error = invOff + " does not match " + invBin + " (first list not after the header)";
        return false;
    }

    // 3. Choose the barrels: consecutive words while their lists fit in the
    //    target (always at least one word per barrel).
    std::vector<BarrelRange> barrels;
    uint32_t lo = 0;
    while (lo < numWords) {
        uint32_t hi = lo;
        while (hi < numWords) {
            uint64_t bytes = offsets[hi + 1] - offsets[lo];   // lists lo ... hi together
            if (hi > lo && bytes > targetBarrelBytes) break;
            hi++;
        }
        barrels.push_back({lo, hi - 1});
        lo = hi;
    }

    // 4. Write every barrel: header, then its byte range of inverted.bin copied
    //    in blocks. The lookup table entries are filled on the way.
    removeOldBarrels(outDir);
    std::vector<uint32_t> barrelOf(numWords);
    std::vector<uint64_t> offsetInBarrel(numWords);
    std::vector<char> block;
    stats.smallestBarrel = barrels.empty() ? 0 : UINT64_MAX;

    for (uint32_t b = 0; b < barrels.size(); b++) {
        const BarrelRange& r = barrels[b];
        const uint64_t start = offsets[r.first];
        const uint64_t bytes = offsets[r.last + 1] - start;
        const uint32_t words = r.last - r.first + 1;

        for (uint32_t w = r.first; w <= r.last; w++) {
            barrelOf[w] = b;
            offsetInBarrel[w] = BARREL_HEADER_BYTES + (offsets[w] - start);
        }

        std::string path = barrelPath(outDir, b);
        std::ofstream out(path, std::ios::binary);
        if (!out) {
            error = "cannot create " + path;
            return false;
        }
        writeU32(out, BARREL_MAGIC);
        writeU32(out, b);
        writeU32(out, r.first);
        writeU32(out, words);

        in.seekg(static_cast<std::streamoff>(start));
        uint64_t left = bytes;
        while (left > 0) {
            uint64_t chunk = std::min(left, COPY_BLOCK_BYTES);
            block.resize(chunk);
            if (!in.read(block.data(), static_cast<std::streamsize>(chunk))) {
                error = "could not read " + invBin + " for barrel " + std::to_string(b);
                return false;
            }
            out.write(block.data(), static_cast<std::streamsize>(chunk));
            left -= chunk;
        }
        if (!out) {
            error = "could not write " + path;
            return false;
        }

        stats.totalListBytes += bytes;
        stats.smallestBarrel = std::min(stats.smallestBarrel, bytes);
        stats.largestBarrel = std::max(stats.largestBarrel, bytes);
        stats.widestBarrel = std::max(stats.widestBarrel, words);
    }

    // 5. Write the lookup table barrels.bin.
    std::string tablePath = barrelTablePath(outDir);
    std::ofstream table(tablePath, std::ios::binary);
    if (!table) {
        error = "cannot create " + tablePath;
        return false;
    }
    writeU32(table, BARREL_TABLE_MAGIC);
    writeU32(table, static_cast<uint32_t>(barrels.size()));
    writeU32(table, numWords);
    for (const BarrelRange& r : barrels) {
        writeU32(table, r.first);
        writeU32(table, r.last);
    }
    for (uint32_t w = 0; w < numWords; w++) {
        writeU32(table, barrelOf[w]);
        writeU64(table, offsetInBarrel[w]);
    }
    if (!table) {
        error = "could not write " + tablePath;
        return false;
    }

    stats.numBarrels = static_cast<uint32_t>(barrels.size());
    stats.numWords = numWords;
    return true;
}
