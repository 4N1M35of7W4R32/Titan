#include "tb.h"

#include "tbprobe.h"

namespace titan::tb {
namespace {

unsigned ep_of(const Position& pos) {
    return pos.ep_square() == NO_SQUARE ? 0 : unsigned(pos.ep_square());
}

// Wins and losses that the fifty-move rule turns into draws score near zero.
int score_of(unsigned wdl) {
    switch (wdl) {
    case TB_WIN : return WIN_SCORE;
    case TB_CURSED_WIN : return 1;
    case TB_BLESSED_LOSS : return -1;
    case TB_LOSS : return -WIN_SCORE;
    default : return 0;
    }
}

bool covers(const Position& pos) {
    return popcount(pos.pieces()) <= largest() && !pos.castling_rights();
}

}  // namespace

int init(const std::string& path) {
    tb_init(path.c_str());
    return largest();
}

int largest() { return int(TB_LARGEST); }

bool probe_wdl(const Position& pos, int& score) {
    // WDL tables are only exact right after a capture or pawn move.
    if (!covers(pos) || pos.halfmove_clock() != 0)
        return false;
    const unsigned r = tb_probe_wdl(
      pos.pieces(WHITE), pos.pieces(BLACK), pos.pieces(KING), pos.pieces(QUEEN), pos.pieces(ROOK),
      pos.pieces(BISHOP), pos.pieces(KNIGHT), pos.pieces(PAWN), 0, 0, ep_of(pos),
      pos.side_to_move() == WHITE);
    if (r == TB_RESULT_FAILED)
        return false;
    score = score_of(r);
    return true;
}

bool probe_root(const Position& pos, Move& best, int& score) {
    if (!covers(pos))
        return false;
    const unsigned r = tb_probe_root(
      pos.pieces(WHITE), pos.pieces(BLACK), pos.pieces(KING), pos.pieces(QUEEN), pos.pieces(ROOK),
      pos.pieces(BISHOP), pos.pieces(KNIGHT), pos.pieces(PAWN), unsigned(pos.halfmove_clock()), 0,
      ep_of(pos), pos.side_to_move() == WHITE, nullptr);
    if (r == TB_RESULT_FAILED || r == TB_RESULT_CHECKMATE || r == TB_RESULT_STALEMATE)
        return false;
    std::string uci = square_name(Square(TB_GET_FROM(r))) + square_name(Square(TB_GET_TO(r)));
    switch (TB_GET_PROMOTES(r)) {
    case TB_PROMOTES_QUEEN : uci += 'q'; break;
    case TB_PROMOTES_ROOK : uci += 'r'; break;
    case TB_PROMOTES_BISHOP : uci += 'b'; break;
    case TB_PROMOTES_KNIGHT : uci += 'n'; break;
    default : break;
    }
    best  = parse_uci_move(pos, uci);
    score = score_of(TB_GET_WDL(r));
    return bool(best);
}

}  // namespace titan::tb
