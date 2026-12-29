#include "nnue.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#if (defined(__x86_64__) || defined(_M_X64)) && defined(__GNUC__)
  #define TITAN_X86_DISPATCH
  #include <immintrin.h>
#endif

namespace titan::nnue {

extern const unsigned char EmbeddedNet[];
extern const std::size_t   EmbeddedNetSize;

namespace {

struct Network {
    alignas(32) std::int16_t features[INPUTS][HIDDEN];
    alignas(32) std::int16_t bias[HIDDEN];
    alignas(32) std::int16_t output[2][HIDDEN];  // side to move, then the other
    std::int32_t outputBias;
};

Network net;
bool    isLoaded = false;

// File layout (little-endian): "TTN1", int32 hidden size, then the arrays above.
bool parse(const unsigned char* data, std::size_t size) {
    constexpr std::size_t body =
      sizeof net.features + sizeof net.bias + sizeof net.output + sizeof net.outputBias;
    std::int32_t hidden = 0;
    if (size != 8 + body || std::memcmp(data, "TTN1", 4) != 0)
        return false;
    std::memcpy(&hidden, data + 4, 4);
    if (hidden != HIDDEN)
        return false;
    const unsigned char* p    = data + 8;
    auto                 read = [&p](void* out, std::size_t n) {
        std::memcpy(out, p, n);
        p += n;
    };
    read(net.features, sizeof net.features);
    read(net.bias, sizeof net.bias);
    read(net.output, sizeof net.output);
    read(&net.outputBias, sizeof net.outputBias);
    return isLoaded = true;
}

int finish(std::int64_t sum) {
    const std::int64_t value = (sum / QA + net.outputBias) * SCALE / (QA * QB);
    return int(std::clamp<std::int64_t>(value, -20000, 20000));
}

#if defined(TITAN_X86_DISPATCH)
// v * w fits in int16 because |w| <= 127, so madd(v * w, v) gives v^2 * w.
__attribute__((target("avx2"))) int evaluate_avx2(const Accumulator& acc, Color stm) {
    const __m256i zero = _mm256_setzero_si256(), top = _mm256_set1_epi16(QA);
    __m256i       sum  = zero;
    for (int side = 0; side < 2; ++side) {
        const std::int16_t* a = acc.v[side ? ~stm : stm];
        for (int i = 0; i < HIDDEN; i += 16) {
            __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(a + i));
            v         = _mm256_min_epi16(_mm256_max_epi16(v, zero), top);
            const __m256i w =
              _mm256_loadu_si256(reinterpret_cast<const __m256i*>(net.output[side] + i));
            sum = _mm256_add_epi32(sum, _mm256_madd_epi16(_mm256_mullo_epi16(v, w), v));
        }
    }
    alignas(32) std::int32_t lanes[8];
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(lanes), sum);
    std::int64_t total = 0;
    for (int x : lanes)
        total += x;
    return finish(total);
}

const bool HasAvx2 = __builtin_cpu_supports("avx2");
#endif

}  // namespace

bool loaded() { return isLoaded; }

bool load_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    const std::vector<unsigned char> data{std::istreambuf_iterator<char>(in),
                                          std::istreambuf_iterator<char>()};
    return parse(data.data(), data.size());
}

bool load_embedded() { return EmbeddedNetSize > 1 && parse(EmbeddedNet, EmbeddedNetSize); }

void refresh(const Position& pos, Accumulator& acc) {
    for (Color c : {WHITE, BLACK}) {
        std::copy(net.bias, net.bias + HIDDEN, acc.v[c]);
        Bitboard b = pos.pieces();
        while (b) {
            const Square        s = pop_lsb(b);
            const std::int16_t* w = net.features[feature(c, pos.piece_on(s), s)];
            for (int i = 0; i < HIDDEN; ++i)
                acc.v[c][i] = std::int16_t(acc.v[c][i] + w[i]);
        }
    }
}

void update(const Position& pos, Move m, const Accumulator& from, Accumulator& to) {
    const Square src = m.from(), dst = m.to();
    const Piece  mover = pos.piece_on(src);
    const Color  us    = color_of(mover);
    struct Change {
        Piece  piece;
        Square square;
    };
    Change added[2], removed[2];
    int    na = 0, nr = 0;

    removed[nr++] = {mover, src};
    added[na++]   = {m.is_promotion() ? make_piece(us, m.promotion_type()) : mover, dst};
    if (m.kind() == EN_PASSANT)
        removed[nr++] = {make_piece(~us, PAWN), dst + (us == WHITE ? -8 : 8)};
    else if (pos.piece_on(dst) != NO_PIECE)
        removed[nr++] = {pos.piece_on(dst), dst};
    else if (m.kind() == KING_CASTLE) {
        removed[nr++] = {make_piece(us, ROOK), src + 3};
        added[na++]   = {make_piece(us, ROOK), src + 1};
    } else if (m.kind() == QUEEN_CASTLE) {
        removed[nr++] = {make_piece(us, ROOK), src - 4};
        added[na++]   = {make_piece(us, ROOK), src - 1};
    }

    for (Color c : {WHITE, BLACK}) {
        std::copy(from.v[c], from.v[c] + HIDDEN, to.v[c]);
        for (int k = 0; k < na; ++k) {
            const std::int16_t* w = net.features[feature(c, added[k].piece, added[k].square)];
            for (int i = 0; i < HIDDEN; ++i)
                to.v[c][i] = std::int16_t(to.v[c][i] + w[i]);
        }
        for (int k = 0; k < nr; ++k) {
            const std::int16_t* w = net.features[feature(c, removed[k].piece, removed[k].square)];
            for (int i = 0; i < HIDDEN; ++i)
                to.v[c][i] = std::int16_t(to.v[c][i] - w[i]);
        }
    }
}

int evaluate_scalar(const Accumulator& acc, Color stm) {
    std::int64_t sum = 0;
    for (int side = 0; side < 2; ++side) {
        const std::int16_t* a = acc.v[side ? ~stm : stm];
        for (int i = 0; i < HIDDEN; ++i) {
            const std::int64_t v = std::clamp<int>(a[i], 0, QA);
            sum += v * v * net.output[side][i];
        }
    }
    return finish(sum);
}

int evaluate(const Accumulator& acc, Color stm) {
#if defined(TITAN_X86_DISPATCH)
    if (HasAvx2)
        return evaluate_avx2(acc, stm);
#endif
    return evaluate_scalar(acc, stm);
}

const char* kernel_name() {
#if defined(TITAN_X86_DISPATCH)
    if (HasAvx2)
        return "avx2";
#endif
    return "scalar";
}

}  // namespace titan::nnue
