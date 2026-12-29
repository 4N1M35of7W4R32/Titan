#include "bitboard.h"

#include <initializer_list>
#include <utility>
#include <vector>

namespace titan::attacks {

Slider   BishopSliders[64];
Slider   RookSliders[64];
Bitboard PawnAttacks[2][64];
Bitboard KnightAttacks[64];
Bitboard KingAttacks[64];
Bitboard Between[64][64];
Bitboard Line[64][64];

namespace {

Bitboard BishopTable[5248];
Bitboard RookTable[102400];

using Offsets = std::initializer_list<std::pair<int, int>>;

bool on_board(int f, int r) { return f >= 0 && f < 8 && r >= 0 && r < 8; }

Bitboard leaper(Square s, Offsets offsets) {
    Bitboard result = 0;
    for (auto [df, dr] : offsets)
        if (on_board(file_of(s) + df, rank_of(s) + dr))
            result |= bb(make_square(file_of(s) + df, rank_of(s) + dr));
    return result;
}

// xorshift64* with a fixed seed, so every build finds the same magics.
struct Prng {
    std::uint64_t s;
    std::uint64_t next() {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return s * 2685821657736338717ULL;
    }
    std::uint64_t sparse() { return next() & next() & next(); }
};

void init_slider(PieceType type, Slider (&sliders)[64], Bitboard* table) {
    [[maybe_unused]] Prng rng{0x9E3779B97F4A7C15ULL};
    for (Square s = 0; s < 64; ++s) {
        // Board edges never change the attack set, except along the piece's own line.
        const Bitboard rankBB = RANK_1 << (8 * rank_of(s));
        const Bitboard fileBB = 0x0101010101010101ULL << file_of(s);
        const Bitboard edges  = ((RANK_1 | RANK_8) & ~rankBB)
                             | ((0x0101010101010101ULL | 0x8080808080808080ULL) & ~fileBB);

        Slider& m = sliders[s];
        m.mask    = slow_slider(type, s, 0) & ~edges;
        m.shift   = 64 - popcount(m.mask);
        m.table   = table;

        // Enumerate every blocker subset (Carry-Rippler).
        std::vector<Bitboard> occupancy, reference;
        Bitboard b = 0;
        do {
            occupancy.push_back(b);
            reference.push_back(slow_slider(type, s, b));
            b = (b - m.mask) & m.mask;
        } while (b);

#if defined(TITAN_PEXT)
        m.magic = 0;
        for (std::size_t i = 0; i < occupancy.size(); ++i)
            m.table[m.index(occupancy[i])] = reference[i];
#else
        std::vector<int> epoch(occupancy.size(), 0);
        for (int attempt = 1;; ++attempt) {
            do
                m.magic = rng.sparse();
            while (popcount((m.magic * m.mask) >> 56) < 6);

            std::size_t i = 0;
            for (; i < occupancy.size(); ++i) {
                const std::size_t idx = m.index(occupancy[i]);
                if (epoch[idx] < attempt) {
                    epoch[idx]   = attempt;
                    m.table[idx] = reference[i];
                } else if (m.table[idx] != reference[i])
                    break;
            }
            if (i == occupancy.size())
                break;
        }
#endif
        table += occupancy.size();
    }
}

void build() {
    for (Square s = 0; s < 64; ++s) {
        PawnAttacks[WHITE][s] = leaper(s, {{-1, 1}, {1, 1}});
        PawnAttacks[BLACK][s] = leaper(s, {{-1, -1}, {1, -1}});
        KnightAttacks[s] =
          leaper(s, {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}});
        KingAttacks[s] =
          leaper(s, {{0, 1}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}});
    }
    init_slider(BISHOP, BishopSliders, BishopTable);
    init_slider(ROOK, RookSliders, RookTable);

    for (Square a = 0; a < 64; ++a)
        for (PieceType t : {BISHOP, ROOK})
            for (Square b = 0; b < 64; ++b)
                if (slow_slider(t, a, 0) & bb(b)) {
                    Line[a][b] = (slow_slider(t, a, 0) & slow_slider(t, b, 0)) | bb(a) | bb(b);
                    Between[a][b] = slow_slider(t, a, bb(b)) & slow_slider(t, b, bb(a));
                }
}

}  // namespace

Bitboard slow_slider(PieceType type, Square s, Bitboard occupied) {
    static constexpr int BishopDirs[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    static constexpr int RookDirs[4][2]   = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    const auto& dirs = type == BISHOP ? BishopDirs : RookDirs;

    Bitboard result = 0;
    for (const auto& d : dirs)
        for (int f = file_of(s) + d[0], r = rank_of(s) + d[1]; on_board(f, r);
             f += d[0], r += d[1]) {
            result |= bb(make_square(f, r));
            if (occupied & bb(make_square(f, r)))
                break;
        }
    return result;
}

void init() {
    static const bool done = (build(), true);  // thread-safe one-time initialisation
    (void) done;
}

}  // namespace titan::attacks
