// ---------------------------------------------------------------
// semantic.cpp
//
// Loads the GloVe word vectors (vectors.bin) and finds similar words with
// our own cosine similarity (see semantic.h).
// ---------------------------------------------------------------

#include "semantic.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <queue>

static const uint32_t VECTORS_MAGIC = 0x53434556;   // the letters "VECS"
static const uint32_t MAX_DIMENSION = 1000;

// Little-endian number at byte p of the buffer (the same on every computer).
static uint32_t u32At(const std::vector<char>& buf, size_t p) {
    uint32_t v = 0;
    for (int i = 3; i >= 0; i--) v = (v << 8) | static_cast<unsigned char>(buf[p + i]);
    return v;
}

static float f32At(const std::vector<char>& buf, size_t p) {
    uint32_t bits = u32At(buf, p);
    float f;
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}

bool WordVectors::load(const std::string& path, size_t lexiconSize, std::string& error) {
    *this = WordVectors();
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open " + path + " (run: python scripts/download_glove.py)";
        return false;
    }
    // Read the whole file at once (about 40 MB), then decode it.
    std::vector<char> buf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto fail = [&](const std::string& why) {
        *this = WordVectors();
        error = path + ": " + why;
        return false;
    };
    if (buf.size() < 16 || u32At(buf, 0) != VECTORS_MAGIC) return fail("not a vectors file");
    uint32_t words = u32At(buf, 4), dim = u32At(buf, 8), count = u32At(buf, 12);
    if (words != lexiconSize) {
        return fail("made for another lexicon (run python scripts/download_glove.py again)");
    }
    if (dim == 0 || dim > MAX_DIMENSION || count > words) return fail("wrong header");
    const size_t record = 4 + 4 * size_t(dim);
    if (buf.size() != 16 + size_t(count) * record) return fail("wrong file size");

    dim_ = dim;
    row_.assign(words, NONE);
    wordOf_.resize(count);
    values_.resize(size_t(count) * dim);
    length_.resize(count);
    for (uint32_t r = 0; r < count; r++) {
        size_t p = 16 + size_t(r) * record;
        uint32_t wordID = u32At(buf, p);
        if (wordID >= words || (r > 0 && wordID <= wordOf_[r - 1])) {
            return fail("wordIDs not increasing or too large");
        }
        row_[wordID] = r;
        wordOf_[r] = wordID;
        double squares = 0;
        for (uint32_t d = 0; d < dim; d++) {
            float v = f32At(buf, p + 4 + 4 * size_t(d));
            values_[size_t(r) * dim + d] = v;
            squares += double(v) * v;
        }
        length_[r] = static_cast<float>(std::sqrt(squares));   // |v|, once per word
    }
    return true;
}

size_t WordVectors::memoryBytes() const {
    return (row_.capacity() + wordOf_.capacity()) * sizeof(uint32_t) +
           (values_.capacity() + length_.capacity()) * sizeof(float);
}

float WordVectors::cosine(uint32_t wordA, uint32_t wordB) const {
    if (!has(wordA) || !has(wordB)) return 0;
    uint32_t a = row_[wordA], b = row_[wordB];
    if (length_[a] == 0 || length_[b] == 0) return 0;
    const float* x = vectorOf(a);
    const float* y = vectorOf(b);
    float dot = 0;
    for (uint32_t d = 0; d < dim_; d++) dot += x[d] * y[d];
    return dot / (length_[a] * length_[b]);
}

std::vector<SimilarWord> WordVectors::similarWords(uint32_t wordID, size_t k,
                                                   const std::function<bool(uint32_t)>& accept) const {
    std::vector<SimilarWord> result;
    if (!has(wordID) || k == 0) return result;
    const uint32_t self = row_[wordID];
    if (length_[self] == 0) return result;
    const float* x = vectorOf(self);

    // a before b in the result: more similar, or as similar and lower wordID.
    auto better = [](const SimilarWord& a, const SimilarWord& b) {
        return a.similarity != b.similarity ? a.similarity > b.similarity : a.wordID < b.wordID;
    };
    // Min-heap of the best k so far: with `better` as the order, the top is the WORST of them.
    std::priority_queue<SimilarWord, std::vector<SimilarWord>, decltype(better)> best(better);

    for (uint32_t r = 0; r < wordOf_.size(); r++) {
        if (r == self || length_[r] == 0) continue;
        if (accept && !accept(wordOf_[r])) continue;
        const float* y = vectorOf(r);
        float dot = 0;
        for (uint32_t d = 0; d < dim_; d++) dot += x[d] * y[d];
        SimilarWord candidate;
        candidate.wordID = wordOf_[r];
        candidate.similarity = dot / (length_[self] * length_[r]);
        if (best.size() < k) {
            best.push(candidate);
        } else if (better(candidate, best.top())) {
            best.pop();
            best.push(candidate);
        }
    }
    result.resize(best.size());
    for (size_t i = result.size(); i-- > 0;) {   // the heap gives the worst first
        result[i] = best.top();
        best.pop();
    }
    return result;
}
