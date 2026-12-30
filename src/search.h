// Iterative-deepening principal variation search, run by one or more threads
// that share a transposition table (Lazy SMP).
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "movegen.h"
#include "nnue.h"
#include "tt.h"

// Bit mask of search features, for A/B testing: transposition table 1, PVS with
// aspiration 2, null move 4, late move reductions 8, shallow pruning 16, check
// extension 32, stability-based time use 64, exchange evaluation 128, capture and
// continuation history 256, singular extensions 512, improving/internal reductions 1024,
// razoring and history pruning 2048, ProbCut 4096, correction history and 50-move
// scaling 8192, deeper late-move reductions 16384.
#ifndef TITAN_FEATURES
  #define TITAN_FEATURES 32767
#endif

namespace titan {

constexpr int MAX_PLY     = 128;
constexpr int INF_SCORE   = 32000;
constexpr int MATE        = 31000;
constexpr int MATE_IN_MAX = MATE - MAX_PLY;
constexpr int DECISIVE    = 28000;  // tablebase and mate scores lie beyond this

struct Limits {
    int               depth    = 0;  // 0 = no limit, for this and the fields below
    std::uint64_t     nodes    = 0;
    int               movetime = 0;
    int               mate     = 0;
    int               time[2]  = {0, 0};
    int               inc[2]   = {0, 0};
    int               movestogo = 0;
    bool              timed    = false;  // wtime/btime was given
    bool              infinite = false;
    bool              ponder   = false;
    std::vector<Move> searchmoves;
};

struct SearchResult {
    Move          best, ponder;
    int           score = 0, depth = 0;
    std::uint64_t nodes = 0;
};

struct Features {
    bool tt            = (TITAN_FEATURES & 1) != 0;
    bool pvs           = (TITAN_FEATURES & 2) != 0;  // with aspiration windows
    bool nullMove      = (TITAN_FEATURES & 4) != 0;
    bool lmr           = (TITAN_FEATURES & 8) != 0;
    bool shallowPrune  = (TITAN_FEATURES & 16) != 0;  // reverse futility, futility, late moves
    bool checkExtend   = (TITAN_FEATURES & 32) != 0;
    bool stabilityTime = (TITAN_FEATURES & 64) != 0;
    bool see           = (TITAN_FEATURES & 128) != 0;
    bool richHistory   = (TITAN_FEATURES & 256) != 0;
    bool singular      = (TITAN_FEATURES & 512) != 0;
    bool refinements   = (TITAN_FEATURES & 1024) != 0;
    bool morePruning   = (TITAN_FEATURES & 2048) != 0;
    bool probCut       = (TITAN_FEATURES & 4096) != 0;
    bool correction    = (TITAN_FEATURES & 8192) != 0;
    bool moreLmr       = (TITAN_FEATURES & 16384) != 0;
};

using InfoFn = std::function<void(const std::string&)>;

class Search {
   public:
    Features           features;
    TranspositionTable tt;
    int                threads = 1;
    int                multiPv = 1;
    bool               useNnue = true;  // when a network is loaded

    // Set by another thread to control a running search.
    std::atomic<bool> stop{false};
    std::atomic<bool> pondering{false};

    Search();
    ~Search();

    void ponderhit();
    void clear();  // forget everything learned (new game)
    // Call before starting a search, from the thread that controls it.
    void prepare(const Limits& limits);
    // Blocks until a limit is reached or `stop` is set. `info` may be empty.
    SearchResult run(Position pos, const InfoFn& info, int moveOverhead = 30);

   private:
    struct Worker;

    std::uint64_t total_nodes() const;
    std::int64_t  elapsed() const;

    Limits                               limits_;
    std::atomic<std::int64_t>            start_{0};
    std::int64_t                         softMs_ = 0, hardMs_ = 0;
    std::atomic<bool>                    abort_{false};
    std::vector<Move>                    rootMoves_;
    std::vector<std::unique_ptr<Worker>> workers_;
};

}  // namespace titan
