#include "movegen.h"

namespace titan {
namespace {

void add_pawn_move(MoveList& list, Square from, Square to, bool capture) {
    if (bb(to) & (RANK_1 | RANK_8))
        for (int k = 3; k >= 0; --k)
            list.add(Move(from, to, (capture ? PROMO_CAPTURE_KNIGHT : PROMO_KNIGHT) + k));
    else
        list.add(Move(from, to, capture ? CAPTURE : QUIET));
}

}  // namespace

void generate_legal(const Position& pos, MoveList& list) {
    list.count = 0;

    const Color    us = pos.side_to_move(), them = ~us;
    const Square   king = pos.king_square(us);
    const Bitboard occupied = pos.pieces(), own = pos.pieces(us), enemy = pos.pieces(them);
    const Bitboard checkers = pos.checkers();

    // King moves: the king is lifted so sliders see through its old square.
    Bitboard targets = attacks::KingAttacks[king] & ~own;
    while (targets) {
        const Square to = pop_lsb(targets);
        if (!(pos.attackers_to(to, occupied ^ bb(king)) & enemy))
            list.add(Move(king, to, (enemy & bb(to)) ? CAPTURE : QUIET));
    }

    if (popcount(checkers) > 1)
        return;  // double check: only the king can move

    // Non-king moves must capture the checker or block it.
    const Bitboard evasion =
      checkers ? attacks::Between[king][lsb(checkers)] | checkers : ~Bitboard(0);

    // Pieces pinned against our king.
    Bitboard pinned  = 0;
    Bitboard snipers = enemy
                     & ((attacks::rook(king, 0) & (pos.pieces(ROOK) | pos.pieces(QUEEN)))
                        | (attacks::bishop(king, 0) & (pos.pieces(BISHOP) | pos.pieces(QUEEN))));
    while (snipers) {
        const Bitboard blockers = attacks::Between[king][pop_lsb(snipers)] & occupied;
        if (popcount(blockers) == 1)
            pinned |= blockers & own;
    }
    auto pin_ray = [&](Square from) {
        return (pinned & bb(from)) ? attacks::Line[king][from] : ~Bitboard(0);
    };

    for (PieceType type : {KNIGHT, BISHOP, ROOK, QUEEN}) {
        Bitboard from_set = pos.pieces(us, type);
        while (from_set) {
            const Square from = pop_lsb(from_set);
            Bitboard b = type == KNIGHT ? attacks::KnightAttacks[from]
                       : type == BISHOP ? attacks::bishop(from, occupied)
                       : type == ROOK   ? attacks::rook(from, occupied)
                                        : attacks::queen(from, occupied);
            b &= ~own & evasion & pin_ray(from);
            while (b) {
                const Square to = pop_lsb(b);
                list.add(Move(from, to, (enemy & bb(to)) ? CAPTURE : QUIET));
            }
        }
    }

    const int up        = us == WHITE ? 8 : -8;
    const int startRank = us == WHITE ? 1 : 6;
    Bitboard  pawns     = pos.pieces(us, PAWN);
    while (pawns) {
        const Square   from    = pop_lsb(pawns);
        const Bitboard allowed = evasion & pin_ray(from);

        Bitboard captures = attacks::PawnAttacks[us][from] & enemy & allowed;
        while (captures)
            add_pawn_move(list, from, pop_lsb(captures), true);

        const Square one = from + up;
        if (!(occupied & bb(one))) {
            if (allowed & bb(one))
                add_pawn_move(list, from, one, false);
            const Square two = one + up;
            if (rank_of(from) == startRank && !(occupied & bb(two)) && (allowed & bb(two)))
                list.add(Move(from, two, DOUBLE_PUSH));
        }

        // En passant: rare, so verify by rebuilding the occupancy. This covers
        // pins, check evasion and the horizontal discovered check.
        const Square ep = pos.ep_square();
        if (ep != NO_SQUARE && (attacks::PawnAttacks[us][from] & bb(ep))) {
            const Square   victim = ep - up;
            const Bitboard after  = (occupied ^ bb(from) ^ bb(victim)) | bb(ep);
            if (!(pos.attackers_to(king, after) & enemy & ~bb(victim)))
                list.add(Move(from, ep, EN_PASSANT));
        }
    }

    // Castling: not out of, through, or into check.
    if (!checkers) {
        auto safe = [&](Square s) { return !(pos.attackers_to(s, occupied) & enemy); };
        const int shift = us == WHITE ? 0 : 2;
        if ((pos.castling_rights() & (WHITE_OO << shift))
            && !(occupied & (bb(king + 1) | bb(king + 2))) && safe(king + 1) && safe(king + 2))
            list.add(Move(king, king + 2, KING_CASTLE));
        if ((pos.castling_rights() & (WHITE_OOO << shift))
            && !(occupied & (bb(king - 1) | bb(king - 2) | bb(king - 3))) && safe(king - 1)
            && safe(king - 2))
            list.add(Move(king, king - 2, QUEEN_CASTLE));
    }
}

Move parse_uci_move(const Position& pos, const std::string& text) {
    MoveList list;
    generate_legal(pos, list);
    for (Move m : list)
        if (to_uci(m) == text)
            return m;
    return Move();
}

GameResult game_result(const Position& pos) {
    MoveList list;
    generate_legal(pos, list);
    if (list.empty())
        return pos.in_check() ? GameResult::CHECKMATE : GameResult::STALEMATE;
    if (pos.has_insufficient_material())
        return GameResult::MATERIAL;
    if (pos.is_fifty_move_rule())
        return GameResult::FIFTY_MOVES;
    if (pos.is_threefold())
        return GameResult::REPETITION;
    return GameResult::ONGOING;
}

std::uint64_t perft(Position& pos, int depth, const std::atomic<bool>* stop) {
    if (depth <= 0)
        return 1;
    if (stop && stop->load(std::memory_order_relaxed))
        return 0;
    MoveList list;
    generate_legal(pos, list);
    if (depth == 1)
        return std::uint64_t(list.size());  // bulk counting
    std::uint64_t nodes = 0;
    for (Move m : list) {
        pos.do_move(m);
        nodes += perft(pos, depth - 1, stop);
        pos.undo_move();
    }
    return nodes;
}

}  // namespace titan
