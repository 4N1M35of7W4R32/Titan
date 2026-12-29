#include "tt.h"

#include <algorithm>
#include <new>

namespace titan {

namespace {
constexpr auto relaxed = std::memory_order_relaxed;
}

bool TranspositionTable::resize(std::size_t megabytes) {
    clusters_.reset();  // release the old table first
    size_ = std::max<std::size_t>(1, megabytes * 1024 * 1024 / sizeof(Cluster));
    clusters_.reset(new (std::nothrow) Cluster[size_]);
    if (clusters_)
        return true;
    size_     = 16384;
    clusters_ = std::make_unique<Cluster[]>(size_);
    return false;
}

void TranspositionTable::clear() {
    for (std::size_t i = 0; i < size_; ++i)
        for (Entry& e : clusters_[i].entry) {
            e.check.store(0, relaxed);
            e.data.store(0, relaxed);
        }
    generation_ = 0;
}

TTData TranspositionTable::probe(Key key) const {
    for (const Entry& e : clusters_[index(key)].entry) {
        const std::uint64_t data = e.data.load(relaxed);
        if (data && (e.check.load(relaxed) ^ data) == key)
            return unpack(data);
    }
    return {};
}

void TranspositionTable::store(Key key, int depth, int score, Bound bound, Move move) {
    Cluster& cluster = clusters_[index(key)];
    Entry*   slot    = nullptr;
    int      worst   = 1 << 30;
    TTData   old;
    for (Entry& e : cluster.entry) {
        const std::uint64_t data = e.data.load(relaxed);
        if (data && (e.check.load(relaxed) ^ data) == key) {
            slot = &e;
            old  = unpack(data);
            break;
        }
        // Otherwise replace an empty or the shallowest entry, preferring old ones.
        const TTData d     = unpack(data);
        const int    worth = data ? d.depth - 8 * int(std::uint8_t(generation_ - d.generation))
                                  : -(1 << 20);
        if (worth < worst) {
            worst = worth;
            slot  = &e;
        }
    }
    // Keep a clearly deeper result for the same position unless the new one is exact.
    if (old && bound != BOUND_EXACT && depth < old.depth - 3 && old.generation == generation_)
        return;
    if (!move && old)
        move = old.move;
    const std::uint64_t data = std::uint64_t(move.data)
                             | std::uint64_t(std::uint16_t(score)) << 16
                             | std::uint64_t(std::uint8_t(depth)) << 32
                             | std::uint64_t(bound) << 40 | std::uint64_t(generation_) << 48;
    slot->data.store(data, relaxed);
    slot->check.store(key ^ data, relaxed);
}

int TranspositionTable::hashfull() const {
    const std::size_t n    = std::min<std::size_t>(250, size_);
    int               used = 0;
    for (std::size_t i = 0; i < n; ++i)
        for (const Entry& e : clusters_[i].entry) {
            const std::uint64_t data = e.data.load(relaxed);
            used += data && unpack(data).generation == generation_;
        }
    return int(used * 1000 / (n * CLUSTER));
}

}  // namespace titan
