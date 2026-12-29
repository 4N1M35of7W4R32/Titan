// Fully legal move generation, game-result detection and perft.
#pragma once

#include <atomic>
#include <cstdint>

#include "position.h"

namespace titan {

struct MoveList {
    // Above the bound for any material that Position::set accepts.
    static constexpr int CAPACITY = 384;

    Move moves[CAPACITY];
    int  count = 0;

    void add(Move m) { moves[count++] = m; }
    const Move* begin() const { return moves; }
    const Move* end() const { return moves + count; }
    int  size() const { return count; }
    bool empty() const { return count == 0; }
};

void generate_legal(const Position& pos, MoveList& list);

// Returns the legal move written as `text` in UCI notation, or a null move.
Move parse_uci_move(const Position& pos, const std::string& text);

enum class GameResult { ONGOING, CHECKMATE, STALEMATE, FIFTY_MOVES, REPETITION, MATERIAL };
GameResult game_result(const Position& pos);

// Counts leaf nodes. A non-null `stop` flag aborts early (count is then partial).
std::uint64_t perft(Position& pos, int depth, const std::atomic<bool>* stop = nullptr);

}  // namespace titan
