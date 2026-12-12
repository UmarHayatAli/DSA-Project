// ---------------------------------------------------------------
// test_semantic.cpp
//
// Unit tests for the word vectors: loading vectors.bin (and refusing broken
// or foreign files), our cosine similarity on vectors with known angles, and
// similarWords() (order, k, filter, ties). On about 600 random vectors,
// similarWords() is compared with a brute-force sort for every word.
// ---------------------------------------------------------------

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "binary_io.h"
#include "semantic.h"

static int passed = 0;
static int failed = 0;

static void check(const std::string& testName, bool ok) {
    (ok ? passed : failed)++;
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << testName << "\n";
}

static bool near(double a, double b) { return std::fabs(a - b) < 1e-5; }

using Vectors = std::vector<std::pair<uint32_t, std::vector<float>>>;

// Write a vectors.bin the way scripts/download_glove.py does.
static void writeFile(const std::string& path, uint32_t lexiconSize, uint32_t dim,
                      const Vectors& vectors, uint32_t magic = 0x53434556) {
    std::ofstream out(path, std::ios::binary);
    writeU32(out, magic);
    writeU32(out, lexiconSize);
    writeU32(out, dim);
    writeU32(out, static_cast<uint32_t>(vectors.size()));
    for (const auto& v : vectors) {
        writeU32(out, v.first);
        for (float x : v.second) writeF32(out, x);
    }
}

static std::vector<uint32_t> ids(const std::vector<SimilarWord>& list) {
    std::vector<uint32_t> out;
    for (const SimilarWord& s : list) out.push_back(s.wordID);
    return out;
}

int main() {
    std::cout << "Semantic (word vectors) unit tests\n";
    const std::string path = "test_semantic_tmp.bin";
    std::string error;

    // ----- small vectors with known angles (dimension 3) -----
    //   wordID 0 (1,0,0)   1 (2,0,0) same direction   2 (0,1,0) right angle
    //   3 (-1,0,0) opposite   5 (1,1,0) 45 degrees   7 (0,0,0) zero
    //   4 and 6 have no vector; the lexicon has 9 words.
    writeFile(path, 9, 3,
              {{0, {1, 0, 0}}, {1, {2, 0, 0}}, {2, {0, 1, 0}}, {3, {-1, 0, 0}},
               {5, {1, 1, 0}}, {7, {0, 0, 0}}});
    WordVectors vec;
    bool loaded = vec.load(path, 9, error);
    check("load a valid file", loaded && vec.size() == 6 && vec.dimension() == 3);
    check("has(): words with and without a vector",
          vec.has(0) && vec.has(5) && !vec.has(4) && !vec.has(6) && !vec.has(8) && !vec.has(99));

    check("cosine of a word with itself = 1", near(vec.cosine(0, 0), 1));
    check("same direction, other length: cosine 1 (length does not matter)", near(vec.cosine(0, 1), 1));
    check("right angle: cosine 0", near(vec.cosine(0, 2), 0));
    check("opposite: cosine -1", near(vec.cosine(0, 3), -1));
    check("45 degrees: cosine 1/sqrt(2)", near(vec.cosine(0, 5), 1 / std::sqrt(2.0)));
    check("cosine is symmetric", near(vec.cosine(5, 2), vec.cosine(2, 5)));
    check("no vector or a zero vector: cosine 0",
          vec.cosine(0, 4) == 0 && vec.cosine(4, 0) == 0 && vec.cosine(0, 7) == 0);

    check("similarWords: most similar first, itself and the zero vector left out",
          ids(vec.similarWords(0, 10)) == std::vector<uint32_t>({1, 5, 2, 3}));
    std::vector<SimilarWord> two = vec.similarWords(0, 2);
    check("similarWords: k limits the list, similarity is returned",
          ids(two) == std::vector<uint32_t>({1, 5}) && near(two[0].similarity, 1) &&
              near(two[1].similarity, 1 / std::sqrt(2.0)));
    check("similarWords: equal similarity, lower wordID first",
          ids(vec.similarWords(5, 3)) == std::vector<uint32_t>({0, 1, 2}));
    check("similarWords: the filter leaves words out",
          ids(vec.similarWords(0, 2, [](uint32_t id) { return id != 1; })) ==
              std::vector<uint32_t>({5, 2}));
    check("similarWords: nothing for a word without a vector, a zero vector or k = 0",
          vec.similarWords(4, 5).empty() && vec.similarWords(7, 5).empty() &&
              vec.similarWords(0, 0).empty());
    check("memory is counted", vec.memoryBytes() >= 6 * 3 * sizeof(float));

    // ----- similarWords equals brute force on random vectors -----
    {
        const uint32_t words = 800, dim = 8;
        Vectors random;
        uint32_t seed = 777;
        auto next = [&seed]() { seed = seed * 1103515245u + 12345u; return (seed >> 16) & 0x7FFF; };
        for (uint32_t id = 0; id < words; id++) {
            if (next() % 4 == 0) continue;   // about a quarter of the words have no vector
            std::vector<float> v(dim);
            for (float& x : v) x = (float(next()) / 0x7FFF - 0.5f) * 2;
            random.push_back({id, v});
        }
        writeFile(path, words, dim, random);
        WordVectors big;
        bool ok = big.load(path, words, error) && big.size() == random.size();
        size_t wrong = 0;
        for (const auto& w : random) {
            std::vector<SimilarWord> all;   // brute force: every other word, sorted
            for (const auto& o : random) {
                if (o.first != w.first) all.push_back({o.first, big.cosine(w.first, o.first)});
            }
            std::sort(all.begin(), all.end(), [](const SimilarWord& a, const SimilarWord& b) {
                return a.similarity != b.similarity ? a.similarity > b.similarity : a.wordID < b.wordID;
            });
            for (size_t k : {1, 5, 20}) {
                std::vector<uint32_t> expect;
                for (size_t i = 0; i < k && i < all.size(); i++) expect.push_back(all[i].wordID);
                if (ids(big.similarWords(w.first, k)) != expect) wrong++;
            }
        }
        std::cout << "        (" << random.size() << " random vectors, k = 1, 5, 20 for each)\n";
        check("random vectors: similarWords equals brute force for every word", ok && wrong == 0);
    }

    // ----- broken or foreign files are refused -----
    const Vectors one = {{0, {1, 0, 0}}};
    WordVectors bad;
    check("missing file is refused",
          !bad.load("no_such_file.bin", 9, error) && !error.empty());
    writeFile(path, 9, 3, one, 0x12345678);
    check("wrong magic is refused", !bad.load(path, 9, error));
    writeFile(path, 9, 3, one);
    check("a file made for another lexicon is refused", !bad.load(path, 10, error));
    writeFile(path, 9, 0, {});
    check("dimension 0 is refused", !bad.load(path, 9, error));
    writeFile(path, 9, 3, {{2, {1, 0, 0}}, {1, {0, 1, 0}}});
    check("wordIDs not increasing are refused", !bad.load(path, 9, error));
    writeFile(path, 9, 3, {{9, {1, 0, 0}}});
    check("a wordID outside the lexicon is refused", !bad.load(path, 9, error));
    writeFile(path, 9, 3, one);
    { std::ofstream extra(path, std::ios::binary | std::ios::app); extra.put('x'); }
    check("a file of the wrong size is refused", !bad.load(path, 9, error));
    check("after a refused file nothing is loaded", bad.size() == 0 && !bad.has(0));

    std::remove(path.c_str());
    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
