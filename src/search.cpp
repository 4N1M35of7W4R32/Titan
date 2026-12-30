#include "search.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

#include "eval.h"
#include "kbnk.h"
#include "tb.h"

namespace titan {
namespace {

std::int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

std::string score_string(int score) {
    if (score >= MATE_IN_MAX)
        return "mate " + std::to_string((MATE - score + 1) / 2);
    if (score <= -MATE_IN_MAX)
        return "mate -" + std::to_string((MATE + score) / 2);
    return "cp " + std::to_string(score);
}

// Mate and tablebase scores are stored relative to the node, not to the root.
int to_tt(int score, int ply) {
    return score >= DECISIVE ? score + ply : score <= -DECISIVE ? score - ply : score;
}
int from_tt(int score, int ply) {
    return score >= DECISIVE ? score - ply : score <= -DECISIVE ? score + ply : score;
}

bool is_tactical(Move m) {
    return m.kind() == CAPTURE || m.kind() == EN_PASSANT || m.is_promotion();
}

std::vector<int> reduction_table(double divisor) {
    std::vector<int> t(64 * 64, 0);
    for (int d = 1; d < 64; ++d)
        for (int n = 1; n < 64; ++n)
            t[d * 64 + n] = int(0.8 + std::log(d) * std::log(n) / divisor);
    return t;
}

int late_move_reduction(int depth, int moveNumber, bool deeper) {
    static const std::vector<int> normal = reduction_table(2.4), strong = reduction_table(2.0);
    return (deeper ? strong : normal)[std::min(depth, 63) * 64 + std::min(moveNumber, 63)];
}

constexpr int NO_EVAL       = INF_SCORE + 1;
constexpr int CORRECTION_SIZE  = 16384;
constexpr int CORRECTION_GRAIN = 256;

// Selects a correction-history slot from the pawn structure.
unsigned pawn_index(const Position& pos) {
    const std::uint64_t h = pos.pieces(WHITE, PAWN) * 0x9E3779B97F4A7C15ULL
                          ^ pos.pieces(BLACK, PAWN) * 0xC2B2AE3D27D4EB4FULL;
    return unsigned(h >> 50);
}
constexpr int HISTORY_LIMIT = 16384;

// Static exchange evaluation: whether the sequence of captures that `m` starts on
// its destination square wins at least `threshold`, both sides always recapturing
// with their least valuable piece. Pins are ignored.
bool see_ge(const Position& pos, Move m, int threshold) {
    static constexpr int VALUE[6] = {100, 320, 330, 500, 900, 20000};
    if (m.is_promotion() || m.kind() == EN_PASSANT || m.kind() == KING_CASTLE
        || m.kind() == QUEEN_CASTLE)
        return threshold <= 0;
    const Square from = m.from(), to = m.to();
    const Piece  victim = pos.piece_on(to);
    int          swap   = (victim == NO_PIECE ? 0 : VALUE[type_of(victim)]) - threshold;
    if (swap < 0)
        return false;
    swap = VALUE[type_of(pos.piece_on(from))] - swap;
    if (swap <= 0)
        return true;

    Bitboard occupied  = (pos.pieces() & ~bb(from)) | bb(to);
    Color    side      = pos.side_to_move();
    Bitboard attackers = pos.attackers_to(to, occupied);
    const Bitboard diagonal = pos.pieces(BISHOP) | pos.pieces(QUEEN);
    const Bitboard straight = pos.pieces(ROOK) | pos.pieces(QUEEN);
    bool result = true;
    while (true) {
        side = ~side;
        attackers &= occupied;
        const Bitboard mine = attackers & pos.pieces(side);
        if (!mine)
            break;
        result = !result;
        int type = PAWN;
        while (type < KING && !(mine & pos.pieces(PieceType(type))))
            ++type;
        if (type == KING)  // the king may capture only an undefended piece
            return (attackers & pos.pieces(~side)) ? !result : result;
        swap = VALUE[type] - swap;
        if (swap < int(result))
            break;
        occupied &= ~bb(lsb(mine & pos.pieces(PieceType(type))));
        // Removing a piece may uncover a slider behind it.
        if (type == PAWN || type == BISHOP || type == QUEEN)
            attackers |= attacks::bishop(to, occupied) & diagonal;
        if (type == ROOK || type == QUEEN)
            attackers |= attacks::rook(to, occupied) & straight;
    }
    return result;
}

int captured_type(const Position& pos, Move m) {
    if (m.kind() == EN_PASSANT)
        return PAWN;
    const Piece victim = pos.piece_on(m.to());
    return victim == NO_PIECE ? KING : type_of(victim);  // KING: nothing captured
}

// Moves a history counter towards +-HISTORY_LIMIT, more slowly as it gets there.
template<typename T>
void gravity(T& entry, int bonus) {
    entry = T(entry + bonus - entry * std::abs(bonus) / HISTORY_LIMIT);
}

struct Line {
    int               score = 0;
    std::vector<Move> pv;
};

}  // namespace

// Everything one search thread owns.
struct Search::Worker {
    Search& s;
    const int id;
    std::atomic<std::uint64_t> nodes{0};
    bool aborted = false;
    bool useNet  = false;
    int  rootDepth = 0;
    int  rootScore = 0;

    Move pv[MAX_PLY + 1][MAX_PLY + 1];
    int  pvLen[MAX_PLY + 1];
    Move killers[MAX_PLY + 1][2];
    int  history[2][64][64];
    int  captureHistory[12][64][6];
    // Indexed by an earlier move (piece and target), then by this one.
    std::int16_t continuation[12 * 64][12 * 64];
    int  corrections[2][CORRECTION_SIZE];  // how far the evaluation tends to be off
    int  moved[MAX_PLY + 1];  // piece and target of the move made at each ply, or -1
    int  evals[MAX_PLY + 1];
    Move excluded[MAX_PLY + 1];  // move left out by a singular-extension search
    nnue::Accumulator acc[MAX_PLY + 1];
    std::vector<Move> previousPv, roots;

    Worker(Search& search, int index) : s(search), id(index) {}

    void reset() {
        nodes = 0;
        aborted = false;
        previousPv.clear();
        std::memset(history, 0, sizeof history);
        std::memset(captureHistory, 0, sizeof captureHistory);
        std::memset(continuation, 0, sizeof continuation);
        std::memset(corrections, 0, sizeof corrections);
        std::fill(excluded, excluded + MAX_PLY + 1, Move());
        std::fill(evals, evals + MAX_PLY + 1, NO_EVAL);
        std::fill(moved, moved + MAX_PLY + 1, -1);
        for (auto& k : killers)
            k[0] = k[1] = Move();
    }

    bool out_of_budget() {
        if (aborted)
            return true;
        if (s.stop.load(std::memory_order_relaxed) || s.abort_.load(std::memory_order_relaxed))
            return aborted = true;
        if (id != 0)
            return false;  // only the main thread watches the clock and node limit
        if (rootDepth <= 1)
            return false;  // always look at every move once
        const std::uint64_t mine = nodes.load(std::memory_order_relaxed);
        const bool poll = (mine & 1023) == 0;
        if (s.limits_.nodes
            && ((s.workers_.size() == 1 && mine >= s.limits_.nodes)
                || (poll && s.total_nodes() >= s.limits_.nodes)))
            return aborted = true;
        if (s.hardMs_ && poll && !s.pondering.load(std::memory_order_relaxed)
            && s.elapsed() >= s.hardMs_)
            return aborted = true;
        return false;
    }

    void count_node() {
        nodes.store(nodes.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    }

    int static_eval(const Position& pos, int ply) const {
        if (int score; useNet && evaluate_mop_up(pos, score))
            return score;
        int v = useNet ? nnue::evaluate(acc[ply], pos.side_to_move()) : evaluate(pos);
        if (s.features.correction) {
            // Drift towards a draw as the fifty-move counter runs.
            v = v * (200 - std::min(pos.halfmove_clock(), 100)) / 200;
            v += corrections[pos.side_to_move()][pawn_index(pos)] / CORRECTION_GRAIN;
            v = std::clamp(v, -DECISIVE + 1, DECISIVE - 1);
        }
        return v;
    }

    void update_correction(const Position& pos, int depth, int error) {
        int&      entry  = corrections[pos.side_to_move()][pawn_index(pos)];
        const int weight = std::min(depth + 1, 16);
        entry = (entry * (256 - weight) + std::clamp(error, -256, 256) * CORRECTION_GRAIN * weight) / 256;
    }

    static int piece_to(const Position& pos, Move m) {
        return pos.piece_on(m.from()) * 64 + m.to();
    }

    int quiet_history(const Position& pos, Move m, int ply) const {
        int v = history[pos.side_to_move()][m.from()][m.to()];
        if (s.features.richHistory) {
            const int now = piece_to(pos, m);
            for (int back = 1; back <= 2; ++back)
                if (ply >= back && moved[ply - back] >= 0)
                    v += continuation[moved[ply - back]][now];
        }
        return v;
    }

    void update_quiet(const Position& pos, Move m, int ply, int bonus) {
        gravity(history[pos.side_to_move()][m.from()][m.to()], bonus);
        const int now = piece_to(pos, m);
        for (int back = 1; back <= 2; ++back)
            if (ply >= back && moved[ply - back] >= 0)
                gravity(continuation[moved[ply - back]][now], bonus);
    }

    void update_capture(const Position& pos, Move m, int bonus) {
        gravity(captureHistory[pos.piece_on(m.from())][m.to()][captured_type(pos, m)], bonus);
    }

    void make(Position& pos, Move m, int ply) {
        moved[ply] = piece_to(pos, m);
        if (useNet)
            nnue::update(pos, m, acc[ply], acc[ply + 1]);
        pos.do_move(m);
    }

    void order(const Position& pos, MoveList& list, int ply, Move first) const;
    int  quiescence(Position& pos, int ply, int alpha, int beta);
    int  negamax(Position& pos, int depth, int ply, int alpha, int beta, bool allowNull = true);
    int  aspiration(Position& pos, int depth, int previous,
                    const std::function<void(int, int)>& onResult);
    void help(Position pos, int maxDepth);
};

// Ordering: the hash or previous PV move, captures (MVV-LVA), queen promotions,
// killers, then quiet moves by history.
void Search::Worker::order(const Position& pos, MoveList& list, int ply, Move first) const {
    int scores[MoveList::CAPACITY];
    for (int i = 0; i < list.count; ++i) {
        const Move m = list.moves[i];
        int        v;
        if (m == first)
            v = 1 << 30;
        else if (is_tactical(m)) {
            const Piece victim = pos.piece_on(m.to());
            const int   gain   = m.kind() == EN_PASSANT ? PAWN + 1
                               : victim != NO_PIECE     ? type_of(victim) + 1
                                                        : 0;
            const int   promo  = m.is_promotion() ? m.promotion_type() : 0;
            v = (1 << 28) + gain * 100 + promo * 10 - type_of(pos.piece_on(m.from()));
            if (s.features.richHistory)
                v = (1 << 28) + gain * HISTORY_LIMIT + promo * 1000
                  + captureHistory[pos.piece_on(m.from())][m.to()][captured_type(pos, m)]
                  - type_of(pos.piece_on(m.from()));
            if (s.features.see && !see_ge(pos, m, 0))
                v = -(1 << 27) + gain;  // losing captures go after the quiet moves
            if (m.is_promotion() && m.promotion_type() != QUEEN)
                v = -(1 << 28) + gain;  // under-promotions are rarely useful
        } else if (m == killers[ply][0])
            v = (1 << 27) + 1;
        else if (m == killers[ply][1])
            v = 1 << 27;
        else
            v = quiet_history(pos, m, ply);
        // Helper threads break ties differently, so that they explore other lines.
        if (id && v < (1 << 24))
            v += int((m.data * 2654435761u + unsigned(id) * 40503u) >> 27);
        scores[i] = v;
    }
    // Insertion sort: lists are short and it is stable.
    for (int i = 1; i < list.count; ++i) {
        const Move m = list.moves[i];
        const int  v = scores[i];
        int        j = i - 1;
        for (; j >= 0 && scores[j] < v; --j) {
            list.moves[j + 1] = list.moves[j];
            scores[j + 1]     = scores[j];
        }
        list.moves[j + 1] = m;
        scores[j + 1]     = v;
    }
}

// Searches captures and queen promotions (every move when in check) until the
// position is quiet, so that the static evaluation is not taken mid-exchange.
int Search::Worker::quiescence(Position& pos, int ply, int alpha, int beta) {
    pvLen[ply] = 0;
    count_node();
    if (out_of_budget())
        return 0;

    MoveList list;
    generate_legal(pos, list);
    const bool inCheck = pos.in_check();
    if (list.empty())
        return inCheck ? -MATE + ply : 0;
    if (pos.is_fifty_move_rule() || pos.has_insufficient_material() || pos.is_search_repetition(ply))
        return 0;
    if (ply >= MAX_PLY - 1)
        return static_eval(pos, ply);

    Move ttMove;
    if (s.features.tt)
        if (const TTData e = s.tt.probe(pos.key())) {
            ttMove          = e.move;
            const int score = from_tt(e.score, ply);
            if ((!s.features.pvs || beta - alpha == 1)
                && (e.bound == BOUND_EXACT || (e.bound == BOUND_LOWER && score >= beta)
                    || (e.bound == BOUND_UPPER && score <= alpha)))
                return score;
        }
    const int originalAlpha = alpha;
    Move      bestMove;

    int best = -INF_SCORE;
    if (!inCheck) {
        best = static_eval(pos, ply);  // the side to move may decline every capture
        if (best >= beta)
            return best;
        alpha = std::max(alpha, best);

        int kept = 0;
        for (Move m : list)
            if (m.is_promotion() ? m.promotion_type() == QUEEN
                                 : m.kind() == CAPTURE || m.kind() == EN_PASSANT)
                list.moves[kept++] = m;
        list.count = kept;
    }
    order(pos, list, ply, ttMove);

    for (Move m : list) {
        if (s.features.see && !inCheck && !see_ge(pos, m, 0))
            continue;
        make(pos, m, ply);
        const int score = -quiescence(pos, ply + 1, -beta, -alpha);
        pos.undo_move();
        if (aborted)
            return 0;
        if (score <= best)
            continue;
        best = score;
        if (score <= alpha)
            continue;
        alpha      = score;
        bestMove   = m;
        pv[ply][0] = m;
        pvLen[ply] = 1 + pvLen[ply + 1];
        std::copy(pv[ply + 1], pv[ply + 1] + pvLen[ply + 1], pv[ply] + 1);
        if (alpha >= beta)
            break;
    }
    if (s.features.tt)
        s.tt.store(pos.key(), 0, to_tt(best, ply),
                   best >= beta ? BOUND_LOWER : alpha > originalAlpha ? BOUND_EXACT : BOUND_UPPER,
                   bestMove);
    return best;
}

int Search::Worker::negamax(Position& pos, int depth, int ply, int alpha, int beta,
                            bool allowNull) {
    if (depth <= 0 && ply > 0)
        return quiescence(pos, ply, alpha, beta);
    pvLen[ply] = 0;
    count_node();
    if (out_of_budget())
        return 0;

    const Features& f = s.features;
    // A hash cutoff needs no move list: positions stored in the table have legal
    // moves, and with a low halfmove clock the fifty-move rule cannot apply.
    if (f.tt && ply > 0 && !excluded[ply] && ply < MAX_PLY - 1 && (!f.pvs || beta - alpha == 1)
        && pos.halfmove_clock() < 90 && !pos.has_insufficient_material()
        && !pos.is_search_repetition(ply) && !(tb::largest()))
        if (const TTData e = s.tt.probe(pos.key()); e && e.depth >= depth) {
            const int score = from_tt(e.score, ply);
            if (e.bound == BOUND_EXACT || (e.bound == BOUND_LOWER && score >= beta)
                || (e.bound == BOUND_UPPER && score <= alpha))
                return score;
        }
    MoveList list;
    generate_legal(pos, list);
    const bool inCheck = pos.in_check();
    if (list.empty())
        return inCheck ? -MATE + ply : 0;  // mate beats every draw rule
    if (ply > 0
        && (pos.is_fifty_move_rule() || pos.has_insufficient_material()
            || pos.is_search_repetition(ply)))
        return 0;
    if (ply >= MAX_PLY - 1)
        return static_eval(pos, ply);
    const Move skip = excluded[ply];
    if (int score; ply > 0 && !skip && tb::largest() && tb::probe_wdl(pos, score))
        return score >= DECISIVE ? score - ply : score <= -DECISIVE ? score + ply : score;

    // With PVS, only nodes with an open window belong to the principal variation.
    const bool pvNode        = beta - alpha > 1;
    const int  originalAlpha = alpha;

    Move ttMove;
    int  ttScore = 0, ttDepth = -1;
    bool ttAtLeast = false;  // the stored score is exact or a lower bound
    Bound ttBound  = Bound();
    if (f.tt)
        if (const TTData e = s.tt.probe(pos.key())) {
            ttMove          = e.move;
            const int score = from_tt(e.score, ply);
            ttScore         = score;
            ttDepth         = e.depth;
            ttAtLeast       = e.bound == BOUND_EXACT || e.bound == BOUND_LOWER;
            ttBound         = Bound(e.bound);
            if (ply > 0 && !skip && e.depth >= depth && (!f.pvs || !pvNode) && pos.halfmove_clock() < 90
                && (e.bound == BOUND_EXACT || (e.bound == BOUND_LOWER && score >= beta)
                    || (e.bound == BOUND_UPPER && score <= alpha)))
                return score;
        }

    // Pruning decisions that rest on the static evaluation.
    const bool canPrune   = ply > 0 && !pvNode && !inCheck && std::abs(beta) < DECISIVE;
    const bool needEval   = !inCheck
                        && (f.refinements || f.correction
                            || (canPrune && (f.shallowPrune || f.nullMove)));
    const int  staticEval = needEval ? static_eval(pos, ply) : 0;
    // A searched score from the table is a better estimate than the evaluation,
    // where its bound allows.
    int eval = staticEval;
    if (f.morePruning && needEval && ttDepth >= 0 && std::abs(ttScore) < DECISIVE) {
        const bool lower = ttAtLeast && ttScore > eval;
        const bool upper = ttBound == BOUND_UPPER || ttBound == BOUND_EXACT;
        if (lower || (upper && ttScore < eval))
            eval = ttScore;
    }
    evals[ply] = needEval ? staticEval : NO_EVAL;
    // Is the side to move better off than at its previous turn?
    const bool improving =
      f.refinements && !inCheck && ply >= 2 && evals[ply - 2] != NO_EVAL && staticEval > evals[ply - 2];
    const bool worsening = f.refinements && !inCheck && !improving;

    // Internal iterative reduction: without a move to try first, search less deeply.
    if (f.refinements && depth >= 4 && ply > 0 && !ttMove && !skip)
        --depth;

    // Reverse futility: far above beta near the leaves.
    if (f.shallowPrune && canPrune && !skip && depth <= 6
        && eval - 80 * depth + (improving ? 60 : 0) >= beta)
        return eval;

    // Razoring: far below alpha near the leaves, only captures can help.
    if (f.morePruning && canPrune && !skip && depth <= 3 && eval + 200 * depth < alpha) {
        const int score = quiescence(pos, ply, alpha, beta);
        if (aborted || score <= alpha)
            return score;
        pvLen[ply] = 0;
    }

    // Null move: if passing still fails high, a real move will too. Skipped with
    // only pawns left, where zugzwang makes that assumption false.
    const Color us = pos.side_to_move();
    if (f.nullMove && allowNull && canPrune && !skip && depth >= 3 && eval >= beta
        && (pos.pieces(us) & ~(pos.pieces(PAWN) | pos.pieces(KING)))) {
        const int r = 3 + depth / 4 + (f.morePruning ? std::min(3, (eval - beta) / 200) : 0);
        if (useNet)
            acc[ply + 1] = acc[ply];
        moved[ply] = -1;
        pos.do_null_move();
        const int score = -negamax(pos, depth - 1 - r, ply + 1, -beta, -beta + 1, false);
        pos.undo_null_move();
        if (aborted)
            return 0;
        if (score >= beta)
            return score >= DECISIVE ? beta : score;
        pvLen[ply] = 0;
    }

    // ProbCut: a good capture that beats beta by a margin in a shallow search
    // will almost certainly beat beta in a full one.
    const int probBeta = beta + 180;
    if (f.probCut && canPrune && !skip && depth >= 5
        && !(ttDepth >= depth - 3 && ttScore < probBeta)) {
        for (Move m : list) {
            if (!is_tactical(m) || !see_ge(pos, m, probBeta - staticEval))
                continue;
            make(pos, m, ply);
            int score = -quiescence(pos, ply + 1, -probBeta, -probBeta + 1);
            if (score >= probBeta && !aborted)
                score = -negamax(pos, depth - 4, ply + 1, -probBeta, -probBeta + 1);
            pos.undo_move();
            if (aborted)
                return 0;
            if (score >= probBeta) {
                if (f.tt)
                    s.tt.store(pos.key(), depth - 3, to_tt(score, ply), BOUND_LOWER, m);
                return score;
            }
        }
        pvLen[ply] = 0;
    }

    if (ply == 0) {
        list.count = 0;
        for (Move m : roots)
            list.add(m);
    }
    Move first = ttMove;
    if (ply < int(previousPv.size()) && (ply == 0 || !first))
        first = previousPv[ply];
    order(pos, list, ply, first);

    // Singular extension: if every other move falls well short of the hash move's
    // score in a shallower search, the hash move is searched one ply deeper.
    int singularExtension = 0;
    if (f.singular && ply > 0 && depth >= 7 && ttMove && !skip && ttAtLeast && ttDepth >= depth - 3
        && std::abs(ttScore) < DECISIVE && ply < 2 * rootDepth) {
        const int target = ttScore - 2 * depth;
        excluded[ply]    = ttMove;
        const int score  = negamax(pos, (depth - 1) / 2, ply, target - 1, target, false);
        excluded[ply]    = Move();
        pvLen[ply]       = 0;
        if (aborted)
            return 0;
        if (score < target)
            singularExtension = 1;
        else if (target >= beta)
            return target;  // several moves beat beta
    }

    int  best = -INF_SCORE, moveNumber = 0;
    Move bestMove;
    Move triedQuiet[64], triedCapture[32];
    int  quiets = 0, captures = 0;
    for (Move m : list) {
        if (m == skip)
            continue;
        ++moveNumber;
        const bool quiet  = !is_tactical(m);
        const bool killer = m == killers[ply][0] || m == killers[ply][1];
        // Skip moves that simply lose material, near the leaves.
        if (f.see && ply > 0 && !inCheck && depth <= 6 && moveNumber > 1 && best > -DECISIVE
            && !see_ge(pos, m, (quiet ? -50 : -90) * depth))
            continue;
        const int past = quiet && f.richHistory ? quiet_history(pos, m, ply) : 0;
        // Late quiet moves that have kept failing are not worth a look near the leaves.
        if (f.morePruning && canPrune && quiet && !killer && depth <= 4 && moveNumber > 1
            && best > -DECISIVE && past < -4000 * depth)
            continue;
        const bool losing = f.moreLmr && !quiet && !m.is_promotion() && !see_ge(pos, m, 0);
        make(pos, m, ply);
        const bool givesCheck = pos.in_check();

        // Skip hopeless late quiet moves near the leaves.
        if (f.shallowPrune && canPrune && quiet && !givesCheck && depth <= 3 && best > -DECISIVE
            && (moveNumber > (4 + 3 * depth * depth) * (worsening ? 2 : 3) / 3 || staticEval + 100 + 100 * depth <= alpha)) {
            pos.undo_move();
            continue;
        }

        // Extend checks, bounded so that perpetual checks cannot run away.
        int extension = f.checkExtend && givesCheck && ply < 2 * rootDepth;
        if (singularExtension && m == ttMove)
            extension = 1;
        const int newDepth = depth - 1 + extension;

        int score;
        if (moveNumber == 1 || (!f.pvs && !f.lmr))
            score = -negamax(pos, newDepth, ply + 1, -beta, -alpha);
        else {
            int r = 0;
            if (f.lmr && depth >= 3 && moveNumber > (pvNode ? 3 : 2) && (quiet || losing)
                && !killer && !inCheck && !givesCheck)
                r = std::clamp(late_move_reduction(depth, moveNumber, f.moreLmr) - pvNode + worsening
                                 - past / (f.moreLmr ? HISTORY_LIMIT / 2 : HISTORY_LIMIT),
                               0, newDepth - 1);
            // Zero-window probe; re-search only if it might improve alpha.
            score = -negamax(pos, newDepth - r, ply + 1, -alpha - 1, -alpha);
            if (r && score > alpha && !aborted)
                score = -negamax(pos, newDepth, ply + 1, -alpha - 1, -alpha);
            if (score > alpha && score < beta && !aborted)
                score = -negamax(pos, newDepth, ply + 1, -beta, -alpha);
        }
        pos.undo_move();
        if (aborted)
            return 0;
        const bool raises = score > best && score > alpha;
        if (!(raises && score >= beta)) {  // remember moves that did not cut off
            if (quiet && quiets < 64)
                triedQuiet[quiets++] = m;
            else if (!quiet && captures < 32)
                triedCapture[captures++] = m;
        }
        if (score <= best)
            continue;
        best = score;
        if (score <= alpha)
            continue;
        alpha      = score;
        bestMove   = m;
        pv[ply][0] = m;
        pvLen[ply] = 1 + pvLen[ply + 1];
        std::copy(pv[ply + 1], pv[ply + 1] + pvLen[ply + 1], pv[ply] + 1);
        if (ply == 0)
            rootScore = score;
        if (alpha >= beta) {
            if (quiet) {
                if (!(m == killers[ply][0])) {
                    killers[ply][1] = killers[ply][0];
                    killers[ply][0] = m;
                }
                if (!f.richHistory) {
                    int& h = history[us][m.from()][m.to()];
                    h      = std::min(h + depth * depth, 1 << 23);
                }
            }
            if (f.richHistory) {
                const int bonus = std::clamp(170 * depth - 100, 40, 1700);
                if (quiet) {
                    update_quiet(pos, m, ply, bonus);
                    for (int i = 0; i < quiets; ++i)
                        update_quiet(pos, triedQuiet[i], ply, -bonus);
                } else
                    update_capture(pos, m, bonus);
                for (int i = 0; i < captures; ++i)
                    update_capture(pos, triedCapture[i], -bonus);
            }
            break;
        }
    }
    if (skip)
        return best == -INF_SCORE ? originalAlpha : best;  // not the position's value
    // Where quiet play settles the node, learn how far the evaluation was off. A
    // bound only counts when it is on the informative side of the evaluation.
    if (f.correction && !inCheck && (!bestMove || !is_tactical(bestMove))
        && std::abs(best) < DECISIVE && !(best >= beta && best <= staticEval)
        && !(best <= originalAlpha && best >= staticEval))
        update_correction(pos, depth, best - staticEval);
    // A restricted root (searchmoves, MultiPV) must not be recorded as the position's value.
    if (f.tt && (ply > 0 || int(roots.size()) == list.size()) && (ply > 0 || s.limits_.searchmoves.empty()))
        s.tt.store(pos.key(), depth, to_tt(best, ply),
                   best >= beta ? BOUND_LOWER : alpha > originalAlpha ? BOUND_EXACT : BOUND_UPPER,
                   bestMove);
    return best;
}

// One root search inside an aspiration window that widens on failure.
// onResult(alpha, beta) runs after every attempt.
int Search::Worker::aspiration(Position& pos, int depth, int previous,
                               const std::function<void(int, int)>& onResult) {
    int window = 30;
    int alpha = -INF_SCORE, beta = INF_SCORE;
    if (s.features.pvs && depth >= 5 && std::abs(previous) < DECISIVE) {
        alpha = previous - window;
        beta  = previous + window;
    }
    while (true) {
        const int score = negamax(pos, depth, 0, alpha, beta);
        onResult(alpha, beta);
        const bool failLow  = !aborted && score <= alpha && alpha > -INF_SCORE;
        const bool failHigh = !aborted && score >= beta && beta < INF_SCORE;
        if (!failLow && !failHigh)
            return score;
        window *= 2;
        if (failLow)
            alpha = window > 500 ? -INF_SCORE : score - window;
        else
            beta = window > 500 ? INF_SCORE : score + window;
    }
}

// Helper threads only fill the shared table for the main thread.
void Search::Worker::help(Position pos, int maxDepth) {
    int score = 0;
    for (int depth = 1 + (id & 1); depth <= maxDepth && !aborted; ++depth) {
        rootDepth = depth;
        score     = aspiration(pos, depth, score, [this](int, int) {
            if (pvLen[0] > 0)
                previousPv.assign(pv[0], pv[0] + pvLen[0]);
        });
    }
}

Search::Search() = default;
Search::~Search() = default;

std::int64_t Search::elapsed() const { return now_ms() - start_.load(); }

std::uint64_t Search::total_nodes() const {
    std::uint64_t n = 0;
    for (const auto& w : workers_)
        n += w->nodes.load(std::memory_order_relaxed);
    return n;
}

void Search::ponderhit() {
    start_    = now_ms();  // the clock starts now
    pondering = false;
}

void Search::clear() { tt.clear(); }

void Search::prepare(const Limits& limits) {
    limits_   = limits;
    stop      = false;
    pondering = limits.ponder;
    start_    = now_ms();
}

SearchResult Search::run(Position pos, const InfoFn& info, int moveOverhead) {
    abort_ = false;
    softMs_ = hardMs_ = 0;
    if (limits_.movetime)
        hardMs_ = std::max(1, limits_.movetime - moveOverhead);
    else if (limits_.timed) {
        const Color us     = pos.side_to_move();
        const int   left   = std::max(1, limits_.time[us] - moveOverhead);
        const int   moves  = limits_.movestogo ? std::min(limits_.movestogo, 30) : 25;
        const int   target = left / moves + limits_.inc[us] * 3 / 4;
        hardMs_ = std::max(1, std::min(target * 4, limits_.movestogo == 1 ? left : left / 2));
        softMs_ = std::max<std::int64_t>(1, std::min<std::int64_t>(target, hardMs_));
    }

    MoveList legal;
    generate_legal(pos, legal);
    rootMoves_.clear();
    for (Move m : legal)
        if (limits_.searchmoves.empty()
            || std::find(limits_.searchmoves.begin(), limits_.searchmoves.end(), m)
                 != limits_.searchmoves.end())
            rootMoves_.push_back(m);

    SearchResult result;
    if (rootMoves_.empty()) {
        result.score = pos.in_check() ? -MATE : 0;
        return result;
    }
    result.best = rootMoves_.front();  // always have a legal answer

    // In a tablebase position, play the DTZ-optimal move.
    int  tbScore = 0;
    Move tbMove;
    const bool inTables = tb::largest() && tb::probe_root(pos, tbMove, tbScore)
                       && std::find(rootMoves_.begin(), rootMoves_.end(), tbMove)
                            != rootMoves_.end();
    if (inTables) {
        result.best  = tbMove;
        result.score = tbScore;
        if (info)
            info("info depth 1 score cp " + std::to_string(tbScore) + " tbhits 1 pv "
                 + to_uci(tbMove));
        return result;
    }

    // King, bishop and knight against king is played from a computed table.
    // When there is too little time to build it, that happens in the background.
    if (kbnk::applies(pos) && !kbnk::ready() && hardMs_ && hardMs_ < 8000)
        kbnk::prepare();
    else if (kbnk::applies(pos)) {
        int bestValue = -INF_SCORE;
        for (Move m : rootMoves_) {
            pos.do_move(m);
            int value = 0;  // a capture or stalemate draws
            if (kbnk::applies(pos)) {
                if (const auto d = kbnk::distance(pos)) {
                    const bool winning = pos.pieces(pos.side_to_move()) == pos.pieces(pos.side_to_move(), KING);
                    value = winning ? MATE - (*d + 1) : -MATE + (*d + 1);
                    // Never walk into a repetition while winning.
                    if (winning && pos.repetition_count() > 0)
                        value = DECISIVE - *d;
                }
            }
            pos.undo_move();
            if (value > bestValue) {
                bestValue   = value;
                result.best = m;
            }
        }
        result.score = bestValue;
        result.depth = 1;
        if (info)
            info("info depth 1 score " + score_string(bestValue) + " pv " + to_uci(result.best));
        return result;
    }

    const int count = std::clamp(threads, 1, 256);
    while (int(workers_.size()) < count)
        workers_.push_back(std::make_unique<Worker>(*this, int(workers_.size())));
    workers_.resize(count);
    const bool net = useNnue && nnue::loaded();
    for (auto& w : workers_) {
        w->reset();
        w->useNet = net;
        w->roots  = rootMoves_;
        if (net)
            nnue::refresh(pos, w->acc[0]);
    }

    int maxDepth = limits_.depth ? std::min(limits_.depth, MAX_PLY - 1) : MAX_PLY - 1;
    if (limits_.mate)
        maxDepth = std::min(maxDepth, 2 * limits_.mate);

    tt.new_search();
    std::vector<std::thread> helpers;
    for (int i = 1; i < count; ++i)
        helpers.emplace_back([this, i, pos, maxDepth] { workers_[i]->help(pos, maxDepth); });

    Worker&   main  = *workers_[0];
    const int lines = std::min<int>(std::max(1, multiPv), int(rootMoves_.size()));
    std::vector<Line> line(lines);
    int  stable = 0;  // iterations for which the best move has not changed
    Move printed;     // first move of the latest "pv" sent

    auto report = [&](int depth, int number, const Line& l, const char* bound) {
        if (!info)
            return;
        const std::int64_t  ms = elapsed();
        const std::uint64_t n  = total_nodes();
        std::string s = "info depth " + std::to_string(depth) + " multipv " + std::to_string(number)
                      + " score " + score_string(l.score) + bound + " nodes " + std::to_string(n)
                      + " nps "
                      + std::to_string(n * 1000 / std::uint64_t(std::max<std::int64_t>(1, ms)))
                      + " hashfull " + std::to_string(features.tt ? tt.hashfull() : 0) + " time "
                      + std::to_string(ms) + " pv";
        for (Move m : l.pv)
            s += ' ' + to_uci(m);
        info(s);
    };

    for (int depth = 1; depth <= maxDepth; ++depth) {
        main.rootDepth           = depth;
        const Move previousBest  = result.best;
        const int  previousScore = result.score;

        // MultiPV: line k searches the root moves not already taken by lines 0..k-1.
        for (int k = 0; k < lines && !main.aborted; ++k) {
            main.roots = rootMoves_;
            for (int j = 0; j < k; ++j)
                if (!line[j].pv.empty())
                    std::erase(main.roots, line[j].pv.front());
            main.previousPv = line[k].pv;

            const int score = main.aspiration(pos, depth, line[k].score, [&](int, int beta) {
                if (main.pvLen[0] == 0)
                    return;
                line[k].pv.assign(main.pv[0], main.pv[0] + main.pvLen[0]);
                line[k].score   = main.rootScore;
                main.previousPv = line[k].pv;
                if (lines > 1)
                    return;
                // Report every finished iteration, and any other change of move,
                // so the last "pv" printed starts with the move that is played.
                const Move move     = line[0].pv.front();
                const bool failHigh = main.rootScore >= beta && beta < INF_SCORE;
                if ((!main.aborted && !failHigh) || !(move == printed)) {
                    report(depth, 1, line[0], main.rootScore >= beta ? " lowerbound" : "");
                    printed = move;
                }
                result.best   = move;
                result.ponder = line[0].pv.size() > 1 ? line[0].pv[1] : Move();
            });
            if (!main.aborted)
                line[k].score = score;
        }
        if (main.aborted)
            break;

        if (lines > 1) {
            std::stable_sort(line.begin(), line.end(),
                             [](const Line& a, const Line& b) { return a.score > b.score; });
            for (int k = 0; k < lines; ++k)
                report(depth, k + 1, line[k], "");
            if (!line[0].pv.empty()) {
                result.best   = line[0].pv.front();
                result.ponder = line[0].pv.size() > 1 ? line[0].pv[1] : Move();
            }
        }
        result.score = line[0].score;
        result.depth = depth;

        if (limits_.mate && result.score >= MATE - 2 * limits_.mate)
            break;

        stable = result.best == previousBest ? stable + 1 : 0;
        // Spend less on a settled move, more when the move or score is shifting.
        double scale = 0.5;  // the next iteration would cost several times this one
        if (features.stabilityTime && depth >= 5) {
            scale = 0.9 - 0.07 * std::min(stable, 7);
            if (result.score < previousScore - 30)
                scale *= 1.5;
        }
        if (softMs_ && !pondering && double(elapsed()) >= double(softMs_) * scale)
            break;
    }

    abort_ = true;
    for (auto& t : helpers)
        t.join();
    result.nodes = total_nodes();
    return result;
}

}  // namespace titan
