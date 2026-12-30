#include "kbnk.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace titan::kbnk {
namespace {

constexpr int          POSITIONS = 64 * 64 * 64 * 64;  // strong king, bishop, knight, weak king
constexpr std::uint8_t NONE      = 255;

int index(Square k, Square b, Square n, Square weak) {
    return ((k * 64 + b) * 64 + n) * 64 + weak;
}

// Squares the strong side attacks, with `occupied` blocking the bishop.
Bitboard attacked(Square k, Square b, Square n, Bitboard occupied) {
    return attacks::KingAttacks[k] | attacks::KnightAttacks[n] | attacks::bishop(b, occupied);
}

struct Table {
    std::vector<std::uint8_t> strongToMove, weakToMove;  // plies to mate

    Table() : strongToMove(POSITIONS, NONE), weakToMove(POSITIONS, NONE) {
        std::vector<std::uint8_t> escapes(POSITIONS, 0);  // weak-side moves not yet refuted
        std::vector<int>          lost, won;

        // Weak side to move: count its moves and find the mates.
        for (int i = 0; i < POSITIONS; ++i) {
            const Square k = i >> 18, b = (i >> 12) & 63, n = (i >> 6) & 63, weak = i & 63;
            if (!sound(k, b, n, weak))
                continue;
            const Bitboard occupied = bb(k) | bb(b) | bb(n);
            Bitboard       to       = attacks::KingAttacks[weak] & ~attacks::KingAttacks[k] & ~bb(k);
            int            moves    = 0;
            while (to) {
                const Square t = pop_lsb(to);
                // A capture leaves the capturer's square out of the blockers.
                const Square bishop = t == b ? NO_SQUARE : b;
                Bitboard     guard  = attacks::KingAttacks[k];
                if (t != n)
                    guard |= attacks::KnightAttacks[n];
                if (bishop != NO_SQUARE)
                    guard |= attacks::bishop(b, occupied & ~bb(t));
                if (!(guard & bb(t)))
                    ++moves;
            }
            escapes[i] = std::uint8_t(moves);
            if (!moves && (attacked(k, b, n, occupied) & bb(weak))) {
                weakToMove[i] = 0;
                lost.push_back(i);
            }
        }

        // Work backwards: a position with a move to a lost one is won, and a
        // position whose every move reaches a won one is lost.
        for (int ply = 0; !lost.empty(); ply += 2) {
            won.clear();
            for (int i : lost) {
                const Square k = i >> 18, b = (i >> 12) & 63, n = (i >> 6) & 63, weak = i & 63;
                const Bitboard occupied = bb(k) | bb(b) | bb(n) | bb(weak);
                auto add = [&](Square pk, Square pb, Square pn) {
                    if (!sound(pk, pb, pn, weak))
                        return;
                    // With the strong side to move, the weak king cannot be in check.
                    const Bitboard before = bb(pk) | bb(pb) | bb(pn) | bb(weak);
                    if (attacked(pk, pb, pn, before) & bb(weak))
                        return;
                    const int p = index(pk, pb, pn, weak);
                    if (strongToMove[p] == NONE) {
                        strongToMove[p] = std::uint8_t(ply + 1);
                        won.push_back(p);
                    }
                };
                for (Bitboard from = attacks::KingAttacks[k] & ~occupied; from;)
                    add(pop_lsb(from), b, n);
                for (Bitboard from = attacks::bishop(b, occupied) & ~occupied; from;)
                    add(k, pop_lsb(from), n);
                for (Bitboard from = attacks::KnightAttacks[n] & ~occupied; from;)
                    add(k, b, pop_lsb(from));
            }
            lost.clear();
            for (int i : won) {
                const Square k = i >> 18, b = (i >> 12) & 63, n = (i >> 6) & 63, weak = i & 63;
                Bitboard     from = attacks::KingAttacks[weak] & ~(bb(k) | bb(b) | bb(n))
                                & ~attacks::KingAttacks[k];
                while (from) {
                    const int p = index(k, b, n, pop_lsb(from));
                    if (--escapes[p] == 0) {
                        weakToMove[p] = std::uint8_t(ply + 2);
                        lost.push_back(p);
                    }
                }
            }
        }
    }

    static bool sound(Square k, Square b, Square n, Square weak) {
        return k != b && k != n && b != n && weak != k && weak != b && weak != n
            && !(attacks::KingAttacks[k] & bb(weak));
    }
};

std::atomic<bool> built{false};

const Table& table() {
    static const Table t;  // built once, thread-safe
    built = true;
    return t;
}

// Joins the builder at exit, so that it cannot outlive the program's statics.
struct Builder {
    std::once_flag once;
    std::thread    thread;
    ~Builder() {
        if (thread.joinable())
            thread.join();
    }
};

Color strong_side(const Position& pos) {
    return popcount(pos.pieces(WHITE)) == 3 ? WHITE : BLACK;
}

}  // namespace

bool applies(const Position& pos) {
    if (popcount(pos.pieces()) != 4 || pos.castling_rights())
        return false;
    const Color s = strong_side(pos);
    return popcount(pos.pieces(~s)) == 1 && pos.pieces(s, BISHOP) && pos.pieces(s, KNIGHT);
}

void prepare() {
    static Builder builder;
    std::call_once(builder.once, [] { builder.thread = std::thread([] { table(); }); });
}

bool ready() { return built; }

std::optional<int> distance(const Position& pos) {
    const Table& t = table();
    const Color s = strong_side(pos);
    const int   i = index(pos.king_square(s), lsb(pos.pieces(s, BISHOP)),
                          lsb(pos.pieces(s, KNIGHT)), pos.king_square(~s));
    const std::uint8_t d = pos.side_to_move() == s ? t.strongToMove[i] : t.weakToMove[i];
    if (d == NONE)
        return std::nullopt;
    return int(d);
}

}  // namespace titan::kbnk
