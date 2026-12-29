#include "eval.h"

#include <algorithm>
#include <cstdlib>

namespace titan {
namespace {

// Tapered between middlegame and endgame by the amount of non-pawn material.
constexpr int MgValue[6]     = {90, 320, 330, 500, 950, 0};
constexpr int EgValue[6]     = {115, 290, 310, 540, 970, 0};
constexpr int PhaseWeight[6] = {0, 1, 1, 2, 4, 0};
constexpr int PassedMg[8]    = {0, 0, 5, 10, 20, 35, 60, 0};
constexpr int PassedEg[8]    = {0, 10, 15, 30, 50, 80, 130, 0};
constexpr int Tempo          = 12;

// Placement rules for a white piece; black is mirrored.
void placement(PieceType type, Square s, int& mg, int& eg) {
    const int f = file_of(s), r = rank_of(s);
    // 0 in a corner up to 6 in the four centre squares.
    const int centre     = 6 - (std::abs(2 * f - 7) + std::abs(2 * r - 7) - 2) / 2;
    const int fileCentre = 3 - std::abs(2 * f - 7) / 2;  // 0..3
    switch (type) {
    case PAWN :
        mg = fileCentre * r * 3 + (r - 1) * 2;
        eg = (r - 1) * 6;
        break;
    case KNIGHT :
        mg = centre * 9 - 30 - (r == 0 ? 10 : 0);
        eg = centre * 7 - 22;
        break;
    case BISHOP :
        mg = centre * 5 - 14 - (r == 0 ? 12 : 0);
        eg = centre * 4 - 12;
        break;
    case ROOK :
        mg = fileCentre * 5 - 5 + (r == 6 ? 20 : 0);
        eg = r == 6 ? 10 : 0;
        break;
    case QUEEN :
        mg = centre * 2 - 6;
        eg = centre * 5 - 16;
        break;
    default :  // king: shelter early, centralise late
        mg = -r * 15 + (r == 0 ? (f == 6 || f == 2 || f == 1 ? 30 : f == 7 || f == 0 ? 15 : 0) : 0);
        eg = centre * 10 - 30;
        break;
    }
}

}  // namespace

bool evaluate_mop_up(const Position& pos, int& score) {
    for (Color strong : {WHITE, BLACK}) {
        const Color weak = ~strong;
        if (popcount(pos.pieces(weak)) != 1)
            continue;
        const Bitboard bishops = pos.pieces(strong, BISHOP);
        const bool pair = (bishops & DARK_SQUARES) && (bishops & ~DARK_SQUARES);
        const bool bishopKnight = bishops && pos.pieces(strong, KNIGHT);
        if (!(pos.pieces(strong, QUEEN) | pos.pieces(strong, ROOK)) && !pair && !bishopKnight)
            continue;

        const Square k = pos.king_square(weak), mine = pos.king_square(strong);
        const int    f = file_of(k), r = rank_of(k);
        const int    apart = std::abs(f - file_of(mine)) + std::abs(r - rank_of(mine));
        int          drive = (std::abs(2 * f - 7) + std::abs(2 * r - 7)) * 10;  // to the edge
        // Bishop and knight can only mate in a corner of the bishop's colour.
        if (bishopKnight && !pair && !(pos.pieces(strong, QUEEN) | pos.pieces(strong, ROOK))) {
            const bool dark = bishops & DARK_SQUARES;
            const int  toCorner = dark ? std::min(f + r, 14 - f - r)        // a1, h8
                                       : std::min(7 - f + r, f + 7 - r);    // h1, a8
            drive = drive / 4 + (7 - toCorner) * 40;
        }
        int material = 0;
        for (PieceType t : {PAWN, KNIGHT, BISHOP, ROOK, QUEEN})
            material += popcount(pos.pieces(strong, t)) * EgValue[t];
        const int value = 2000 + material + drive + (14 - apart) * 12;
        score           = pos.side_to_move() == strong ? value : -value;
        return true;
    }
    return false;
}

int evaluate(const Position& pos) {
    if (int score; evaluate_mop_up(pos, score))
        return score;
    int mg[2] = {}, eg[2] = {}, phase = 0;
    for (Color c : {WHITE, BLACK}) {
        const int flip = c == WHITE ? 0 : 56;
        Bitboard  b    = pos.pieces(c);
        while (b) {
            const Square    s    = pop_lsb(b);
            const PieceType type = type_of(pos.piece_on(s));
            const Square    rel  = s ^ flip;
            int             pm = 0, pe = 0;
            placement(type, rel, pm, pe);
            mg[c] += MgValue[type] + pm;
            eg[c] += EgValue[type] + pe;
            phase += PhaseWeight[type];

            if (type == PAWN) {
                // Passed: no enemy pawn ahead on this or a neighbouring file.
                Bitboard enemy  = pos.pieces(~c, PAWN);
                bool     passed = true;
                while (enemy && passed) {
                    const Square e = pop_lsb(enemy) ^ flip;
                    passed = std::abs(file_of(e) - file_of(rel)) > 1 || rank_of(e) <= rank_of(rel);
                }
                if (passed) {
                    mg[c] += PassedMg[rank_of(rel)];
                    eg[c] += PassedEg[rank_of(rel)];
                }
            }
        }
        if (popcount(pos.pieces(c, BISHOP)) >= 2) {
            mg[c] += 25;
            eg[c] += 45;
        }
    }
    const Color us = pos.side_to_move();
    phase          = std::min(phase, 24);
    return ((mg[us] - mg[~us]) * phase + (eg[us] - eg[~us]) * (24 - phase)) / 24 + Tempo;
}

}  // namespace titan
