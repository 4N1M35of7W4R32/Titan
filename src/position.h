// Board state: FEN parsing with validation, incremental make/unmake, Zobrist
// hashing and rule-based draw detection.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "bitboard.h"
#include "types.h"

namespace titan {

inline constexpr const char* START_FEN =
  "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

class Position {
   public:
    Position();  // the initial position

    // Parses and validates a FEN. On failure returns a reason and leaves the
    // position unchanged. The two move counters may be omitted.
    std::optional<std::string> set(const std::string& fen);
    std::string fen() const;

    Color    side_to_move() const { return side_; }
    Piece    piece_on(Square s) const { return board_[s]; }
    Bitboard pieces() const { return byColor_[WHITE] | byColor_[BLACK]; }
    Bitboard pieces(Color c) const { return byColor_[c]; }
    Bitboard pieces(Color c, PieceType t) const { return byColor_[c] & byType_[t]; }
    Bitboard pieces(PieceType t) const { return byType_[t]; }
    Square   king_square(Color c) const { return lsb(pieces(c, KING)); }

    int    castling_rights() const { return state_.castling; }
    // Set only when an en passant capture is actually legal.
    Square ep_square() const { return state_.ep; }
    int    halfmove_clock() const { return state_.halfmove; }
    Key    key() const { return state_.key; }
    Key    compute_key() const;  // from scratch, for verification

    // Pieces of either colour attacking a square, for a given occupancy.
    Bitboard attackers_to(Square s, Bitboard occupied) const;
    Bitboard checkers() const {
        return attackers_to(king_square(side_), pieces()) & pieces(~side_);
    }
    bool in_check() const { return checkers() != 0; }

    // The move must be legal in this position.
    void do_move(Move m);
    void undo_move();  // undoes the latest do_move
    // Pass the turn, for null-move pruning. Not allowed while in check.
    void do_null_move();
    void undo_null_move();

    // How many times the current position occurred earlier in the game.
    int  repetition_count() const;
    bool is_threefold() const { return repetition_count() >= 2; }
    // Repetition as scored inside a search `ply` moves deep: one repeat of a
    // position reached after the root, or two repeats of an earlier one.
    bool is_search_repetition(int ply) const;
    bool is_fifty_move_rule() const { return state_.halfmove >= 100; }  // mate takes precedence
    bool has_insufficient_material() const;

   private:
    struct State {
        Key    key      = 0;
        int    castling = 0;
        Square ep       = NO_SQUARE;
        int    halfmove = 0;
        int    sinceNull = 1 << 20;  // plies since the latest null move
        Move   move;
        Piece  captured = NO_PIECE;
    };

    void put(Piece p, Square s);
    void remove(Square s);
    void relocate(Square from, Square to);
    bool ep_is_legal(Square ep, Color capturer) const;
    std::optional<std::string> parse(const std::string& fen);

    Piece              board_[64];
    Bitboard           byColor_[2];
    Bitboard           byType_[6];
    Color              side_     = WHITE;
    int                fullmove_ = 1;
    State              state_;
    std::vector<State> history_;
};

}  // namespace titan
