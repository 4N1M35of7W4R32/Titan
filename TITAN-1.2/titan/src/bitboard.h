// Attack generation. Sliding pieces use "fancy" magic bitboards, or PEXT when
// built with TITAN_PEXT on a BMI2 processor.
#pragma once

#include "types.h"

#if defined(TITAN_PEXT)
  #include <immintrin.h>
#endif

namespace titan::attacks {

struct Slider {
    Bitboard  mask;
    Bitboard  magic;
    Bitboard* table;
    int       shift;

    std::size_t index(Bitboard occupied) const {
#if defined(TITAN_PEXT)
        return _pext_u64(occupied, mask);
#else
        return std::size_t(((occupied & mask) * magic) >> shift);
#endif
    }
};

extern Slider   BishopSliders[64];
extern Slider   RookSliders[64];
extern Bitboard PawnAttacks[2][64];
extern Bitboard KnightAttacks[64];
extern Bitboard KingAttacks[64];
extern Bitboard Between[64][64];  // squares strictly between two aligned squares
extern Bitboard Line[64][64];     // whole line through two aligned squares, else 0

// Must be called once before any other function. Deterministic and idempotent.
void init();

inline Bitboard bishop(Square s, Bitboard occupied) {
    return BishopSliders[s].table[BishopSliders[s].index(occupied)];
}
inline Bitboard rook(Square s, Bitboard occupied) {
    return RookSliders[s].table[RookSliders[s].index(occupied)];
}
inline Bitboard queen(Square s, Bitboard occupied) {
    return bishop(s, occupied) | rook(s, occupied);
}

// Ray-walking reference implementation: builds the tables and checks them.
Bitboard slow_slider(PieceType type, Square s, Bitboard occupied);

}  // namespace titan::attacks
