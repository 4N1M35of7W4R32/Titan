// Core value types shared by every TITAN module.
#pragma once

#include <bit>
#include <cstdint>
#include <string>

namespace titan {

using Bitboard = std::uint64_t;
using Key      = std::uint64_t;
using Square   = int;  // a1 = 0, b1 = 1, ... h8 = 63

constexpr Square NO_SQUARE = 64;

enum Color : int { WHITE, BLACK };
constexpr Color operator~(Color c) { return Color(c ^ 1); }

enum PieceType : int { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NO_PIECE_TYPE };

// Piece = color * 6 + type
using Piece = int;
constexpr Piece NO_PIECE = 12;
constexpr Piece make_piece(Color c, PieceType t) { return c * 6 + t; }
constexpr Color color_of(Piece p) { return Color(p / 6); }
constexpr PieceType type_of(Piece p) { return PieceType(p % 6); }

enum CastlingRight : int { WHITE_OO = 1, WHITE_OOO = 2, BLACK_OO = 4, BLACK_OOO = 8 };

constexpr Square make_square(int file, int rank) { return rank * 8 + file; }
constexpr int file_of(Square s) { return s & 7; }
constexpr int rank_of(Square s) { return s >> 3; }
constexpr Bitboard bb(Square s) { return Bitboard(1) << s; }

constexpr Bitboard RANK_1 = 0xFFULL, RANK_8 = RANK_1 << 56;
constexpr Bitboard DARK_SQUARES = 0xAA55AA55AA55AA55ULL;

inline int popcount(Bitboard b) { return std::popcount(b); }
inline Square lsb(Bitboard b) { return std::countr_zero(b); }
inline Square pop_lsb(Bitboard& b) {
    const Square s = lsb(b);
    b &= b - 1;
    return s;
}

inline std::string square_name(Square s) {
    return {char('a' + file_of(s)), char('1' + rank_of(s))};
}

// 16-bit move: from (6 bits) | to (6 bits) | kind (4 bits).
enum MoveKind : int {
    QUIET, DOUBLE_PUSH, KING_CASTLE, QUEEN_CASTLE, CAPTURE, EN_PASSANT,
    PROMO_KNIGHT = 8, PROMO_BISHOP, PROMO_ROOK, PROMO_QUEEN,
    PROMO_CAPTURE_KNIGHT, PROMO_CAPTURE_BISHOP, PROMO_CAPTURE_ROOK, PROMO_CAPTURE_QUEEN
};

struct Move {
    std::uint16_t data = 0;

    constexpr Move() = default;
    constexpr Move(Square from, Square to, int kind = QUIET)
        : data(std::uint16_t(from | (to << 6) | (kind << 12))) {}

    constexpr Square from() const { return data & 63; }
    constexpr Square to() const { return (data >> 6) & 63; }
    constexpr int kind() const { return data >> 12; }
    constexpr bool is_promotion() const { return kind() >= PROMO_KNIGHT; }
    constexpr PieceType promotion_type() const { return PieceType(KNIGHT + (kind() & 3)); }
    constexpr explicit operator bool() const { return data != 0; }
    constexpr bool operator==(const Move&) const = default;
};

// UCI long algebraic notation, e.g. e2e4, e7e8q; "0000" is the null move.
inline std::string to_uci(Move m) {
    if (!m)
        return "0000";
    std::string s = square_name(m.from()) + square_name(m.to());
    if (m.is_promotion())
        s += "nbrq"[m.kind() & 3];
    return s;
}

}  // namespace titan
