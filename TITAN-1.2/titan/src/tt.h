// Shared transposition table. Entries are two relaxed atomics holding
// (key ^ data, data): a torn write fails the key check instead of being used.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "types.h"

namespace titan {

enum Bound : std::uint8_t { BOUND_NONE, BOUND_UPPER, BOUND_LOWER, BOUND_EXACT };

struct TTData {
    Move  move;
    int   score = 0;  // mate scores are relative to this position
    int   depth = 0;
    Bound bound = BOUND_NONE;
    std::uint8_t generation = 0;
    explicit operator bool() const { return bound != BOUND_NONE; }
};

class TranspositionTable {
   public:
    static constexpr int CLUSTER = 4;

    TranspositionTable() { resize(16); }
    // Returns false (keeping a small table) if the memory cannot be allocated.
    // resize() and clear() must not run while a search is using the table.
    bool resize(std::size_t megabytes);
    void clear();
    void new_search() { ++generation_; }

    TTData probe(Key key) const;
    void   store(Key key, int depth, int score, Bound bound, Move move);
    int    hashfull() const;  // per mille of entries written this search

   private:
    struct Entry {
        std::atomic<std::uint64_t> check{0}, data{0};
    };
    struct alignas(64) Cluster {
        Entry entry[CLUSTER];
    };
    static TTData unpack(std::uint64_t d) {
        return {[d] { Move m; m.data = std::uint16_t(d); return m; }(),
                std::int16_t(d >> 16), std::int8_t(d >> 32), Bound((d >> 40) & 3),
                std::uint8_t(d >> 48)};
    }
    std::size_t index(Key key) const {
        return std::size_t(((key & 0xFFFFFFFFULL) * size_) >> 32);
    }

    std::unique_ptr<Cluster[]> clusters_;
    std::size_t                size_       = 0;
    std::uint8_t               generation_ = 0;
};

}  // namespace titan
