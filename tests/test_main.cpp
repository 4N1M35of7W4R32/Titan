// Unit and integration tests. No external framework.
#include "book.h"
#include "kbnk.h"
#include <iostream>
#include <random>
#include <sstream>
#include <string>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>

#include "eval.h"
#include "movegen.h"
#include "nnue.h"
#include "tb.h"
#include "uci.h"

using namespace titan;

static int failures = 0;
static int scale = 1;  // --quick divides the randomised and perft work, for sanitizers
#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            ++failures; \
            std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; \
        } \
    } while (0)

static Position from(const std::string& fen) {
    Position p;
    const auto error = p.set(fen);
    if (error) {
        ++failures;
        std::cerr << "FAIL rejected " << fen << ": " << *error << "\n";
    }
    return p;
}

static void play(Position& p, const std::string& moves) {
    std::istringstream in(moves);
    for (std::string s; in >> s;) {
        const Move m = parse_uci_move(p, s);
        CHECK(m);
        if (m)
            p.do_move(m);
    }
}

static void test_sliders() {
    std::mt19937_64 rng(1);
    for (int i = 0; i < 200000 / scale; ++i) {
        const Square   s   = int(rng() % 64);
        const Bitboard occ = rng() & rng();
        CHECK(attacks::bishop(s, occ) == attacks::slow_slider(BISHOP, s, occ));
        CHECK(attacks::rook(s, occ) == attacks::slow_slider(ROOK, s, occ));
    }
}

// Reference counts: https://www.chessprogramming.org/Perft_Results
static void test_perft(bool deep) {
    struct Case { const char* fen; int depth; std::uint64_t nodes; bool slow; };
    const Case cases[] = {
      {START_FEN, 5, 4865609, false},
      {START_FEN, 6, 119060324, true},
      {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603, false},
      {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 5, 193690690, true},
      {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 6, 11030083, false},
      {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 7, 178633661, true},
      {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 5, 15833292, false},
      {"r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1", 5, 15833292, false},
      {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 5, 89941194, false},
      {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 5, 164075551, true},
    };
    for (const Case& c : cases) {
        if ((c.slow && !deep) || (scale > 1 && c.nodes > 12000000))
            continue;
        Position p = from(c.fen);
        const auto n = perft(p, c.depth);
        if (n != c.nodes)
            std::cerr << c.fen << " d" << c.depth << " got " << n << " want " << c.nodes << "\n";
        CHECK(n == c.nodes);
    }
}

static void test_make_unmake() {
    std::mt19937 rng(7);
    for (int game = 0; game < 300 / scale; ++game) {
        Position p;
        std::vector<std::string> fens;
        for (int ply = 0; ply < 300; ++ply) {
            MoveList list;
            generate_legal(p, list);
            if (list.empty())
                break;
            fens.push_back(p.fen());
            p.do_move(list.moves[rng() % list.size()]);
            CHECK(p.key() == p.compute_key());
            Position reparsed = from(p.fen());
            CHECK(reparsed.key() == p.key());
        }
        while (!fens.empty()) {
            p.undo_move();
            CHECK(p.fen() == fens.back());
            CHECK(p.key() == p.compute_key());
            fens.pop_back();
        }
    }
}

static void test_rules() {
    Position p;
    play(p, "g1f3 g8f6 f3g1 f6g8");
    CHECK(p.repetition_count() == 1);
    CHECK(game_result(p) == GameResult::ONGOING);
    play(p, "g1f3 g8f6 f3g1 f6g8");
    CHECK(p.is_threefold());
    CHECK(game_result(p) == GameResult::REPETITION);

    // Lost castling rights make an identical-looking board a different position.
    Position c = from("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    play(c, "e1d1 e8d8 d1e1 d8e8");
    CHECK(c.repetition_count() == 0);

    CHECK(game_result(from("rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3"))
          == GameResult::CHECKMATE);
    CHECK(game_result(from("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1")) == GameResult::STALEMATE);
    CHECK(game_result(from("4k3/8/8/8/8/8/8/R3K3 w - - 100 80")) == GameResult::FIFTY_MOVES);
    CHECK(game_result(from("R3k3/8/4K3/8/8/8/8/8 b - - 100 80")) == GameResult::CHECKMATE);
    CHECK(from("4k3/8/8/8/8/8/8/4KB2 w - - 0 1").has_insufficient_material());
    CHECK(from("2b1k3/8/8/8/8/8/8/4KB2 w - - 0 1").has_insufficient_material());
    CHECK(!from("4kb2/8/8/8/8/8/8/4KB2 w - - 0 1").has_insufficient_material());
    CHECK(!from("4k3/8/8/8/8/8/8/3NKN2 w - - 0 1").has_insufficient_material());

    // En passant is recorded only when legal: here it would expose the king.
    CHECK(from("8/8/8/K2pP2r/8/8/8/4k3 w - d6 0 1").ep_square() == NO_SQUARE);
    CHECK(from("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1").ep_square() != NO_SQUARE);
}

static void test_invalid_fens() {
    const char* bad[] = {
      "",
      "8/8/8/8/8/8/8/8 w - - 0 1",
      "4k3/8/8/8/8/8/8/3KK3 w - - 0 1",
      "4k3/8/8/8/8/8/8/P3K3 w - - 0 1",
      "4k3/8/8/8/8/8/8/4K3 x - - 0 1",
      "4k3/8/8/8/8/8/8/4K3 w K - 0 1",
      "4k3/8/8/8/8/8/8/4K3 w - e6 0 1",
      "4k3/8/8/8/8/8/4R3/4K3 w - - 0 1",
      "4k3/9/8/8/8/8/8/4K3 w - - 0 1",
      "4k3/8/8/8/8/8/8/4K3 w - - -1 1",
      "4k3/8/8/8/8/8/8/4K3 w - - 0 1 junk",
      "4k3/8/8/8/8/QQ6/PPPPPPPP/4K3 w - - 0 1",
    };
    Position p;
    const std::string before = p.fen();
    for (const char* fen : bad) {
        const bool rejected = p.set(fen).has_value();
        if (!rejected)
            std::cerr << "accepted: " << fen << "\n";
        CHECK(rejected);
        CHECK(p.fen() == before);
    }
}

static SearchResult search(const Position& p, const Limits& limits, bool exact = false) {
    static Search s;  // large tables: keep off the stack
    s.clear();
    s.features = Features{};
    s.useNnue  = !exact;
    if (exact)  // only techniques that cannot change a fixed-depth score
        s.features = {false, true, false, false, false, false, false, false, false, false, false,
                      false, false, false, false};
    s.prepare(limits);
    return s.run(p, {});
}

// Reference quiescence: textbook alpha-beta, taking the most valuable victim
// first. Without that ordering the capture tree is far too large to finish.
static int reference_quiet(Position& pos, int ply, int alpha, int beta) {
    MoveList list;
    generate_legal(pos, list);
    const bool inCheck = pos.in_check();
    if (list.empty())
        return inCheck ? -MATE + ply : 0;
    if (pos.is_fifty_move_rule() || pos.has_insufficient_material() || pos.is_search_repetition(ply))
        return 0;
    int best = -INF_SCORE;
    if (!inCheck) {
        best = evaluate(pos);
        if (best >= beta)
            return best;
        alpha = std::max(alpha, best);
    }
    auto victim = [&pos](Move m) {
        const Piece p = pos.piece_on(m.to());
        return p == NO_PIECE ? -1 : int(type_of(p));
    };
    std::stable_sort(list.moves, list.moves + list.count,
                     [&](Move a, Move b) { return victim(a) > victim(b); });
    for (Move m : list) {
        const bool tactical = m.is_promotion() ? m.promotion_type() == QUEEN
                                               : m.kind() == CAPTURE || m.kind() == EN_PASSANT;
        if (!inCheck && !tactical)
            continue;
        pos.do_move(m);
        best = std::max(best, -reference_quiet(pos, ply + 1, -beta, -alpha));
        pos.undo_move();
        if (best >= beta)
            break;
        alpha = std::max(alpha, best);
    }
    return best;
}

// Plain minimax using the same leaf and draw rules: alpha-beta must agree.
static int minimax(Position& pos, int depth, int ply) {
    MoveList list;
    generate_legal(pos, list);
    if (list.empty())
        return pos.in_check() ? -MATE + ply : 0;
    if (ply > 0 && (pos.is_fifty_move_rule() || pos.has_insufficient_material()
                    || pos.is_search_repetition(ply)))
        return 0;
    if (depth == 0)
        return reference_quiet(pos, ply, -INF_SCORE, INF_SCORE);
    int best = -INF_SCORE;
    for (Move m : list) {
        pos.do_move(m);
        best = std::max(best, -minimax(pos, depth - 1, ply + 1));
        pos.undo_move();
    }
    return best;
}

static void test_search() {
    Limits d4;
    d4.depth = 4;

    std::mt19937 rng(11);
    for (int i = 0; i < 40 / scale; ++i) {
        Position p;
        for (int ply = int(rng() % 80); ply > 0; --ply) {
            MoveList list;
            generate_legal(p, list);
            if (list.empty())
                break;
            p.do_move(list.moves[rng() % list.size()]);
        }
        Limits d2;
        d2.depth = 2;
        MoveList list;
        generate_legal(p, list);
        if (list.empty())
            continue;
        Position copy = p;
        CHECK(search(p, d2, true).score == minimax(copy, 2, 0));
    }

    // Evaluation is colour-symmetric.
    CHECK(evaluate(from("r3k3/1p3ppp/2n5/8/3P4/5N2/PP3PPP/4K2R w Kq - 0 1"))
          == evaluate(from("4k2r/pp3ppp/5n2/3p4/8/2N5/1P3PPP/R3K3 b Qk - 0 1")));

    SearchResult r = search(from("6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1"), d4);
    CHECK(to_uci(r.best) == "a1a8");
    CHECK(r.score == MATE - 1);
    Limits d12;  // pruning can hide a quiet-move mate at low depth
    d12.depth = 12;
    r = search(from("7k/8/8/8/8/8/R7/1R4K1 w - - 0 1"), d12);
    CHECK(r.score == MATE - 3);  // mate in two
    r = search(from("4k3/8/8/3q4/4P3/8/8/4K3 w - - 0 1"), d4);
    CHECK(to_uci(r.best) == "e4d5");
    r = search(from("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"), d4);
    CHECK(!r.best && r.score == 0);

    // A queen down, with a repetition available, the side takes the draw.
    Position loop = from("6nk/8/8/8/8/8/Q7/6NK w - - 0 1");
    play(loop, "g1f3 g8f6 f3g1 f6g8 g1f3 g8f6 f3g1");
    r = search(loop, d4);
    CHECK(to_uci(r.best) == "f6g8" && r.score == 0);

    Limits nodes;
    nodes.nodes = 5000;
    CHECK(search(Position(), nodes).nodes <= 5000);

    Limits only;
    only.depth = 2;
    Position start;
    only.searchmoves = {parse_uci_move(start, "a2a3")};
    CHECK(to_uci(search(start, only).best) == "a2a3");

    for (int i = 0; i < 2; ++i) {
        Limits timed;
        if (i == 0)
            timed.movetime = 200;
        else {
            timed.timed   = true;
            timed.time[0] = 100;  // nearly out of time
        }
        const auto t0 = std::chrono::steady_clock::now();
        r             = search(Position(), timed);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now() - t0).count();
        CHECK(r.best);
        CHECK(ms <= (i == 0 ? 220 : 60));
    }
}

static void test_tt_and_null() {
    static TranspositionTable tt;
    const Key key = 0x123456789ABCDEF0ULL;
    CHECK(!tt.probe(key));
    tt.store(key, 7, -123, BOUND_EXACT, Move(12, 28, DOUBLE_PUSH));
    const TTData e = tt.probe(key);
    CHECK(e && e.depth == 7 && e.score == -123 && e.move == Move(12, 28, DOUBLE_PUSH));
    CHECK(!tt.probe(key ^ (1ULL << 40)));
    tt.clear();
    CHECK(!tt.probe(key));
    CHECK(tt.resize(1));

    Position p = from("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
    const std::string before = p.fen();
    const Key         k      = p.key();
    p.do_null_move();
    CHECK(p.side_to_move() == BLACK && p.ep_square() == NO_SQUARE && p.key() == p.compute_key());
    p.undo_null_move();
    CHECK(p.fen() == before && p.key() == k);

    // Every feature on: forced mates must still be found, and zugzwang-prone
    // pawn endings must not be broken by null-move pruning.
    Limits deep;
    deep.depth = 12;
    CHECK(search(from("7k/8/8/8/8/8/R7/1R4K1 w - - 0 1"), deep).score == MATE - 3);
    CHECK(search(from("6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1"), deep).score == MATE - 1);
    Limits d14;
    d14.depth = 14;
    const SearchResult r = search(from("8/8/8/4k3/8/4K3/4P3/8 w - - 0 1"), d14);
    CHECK(r.best && r.score > 0);
}

// Uses the real network if one is embedded, otherwise skips.
static void test_nnue() {
    if (!nnue::loaded()) {
        std::cout << "note: no network, NNUE tests skipped\n";
        return;
    }
    std::mt19937 rng(23);
    for (int game = 0; game < 200 / scale; ++game) {
        Position          p;
        nnue::Accumulator acc, next, fresh;
        nnue::refresh(p, acc);
        for (int ply = 0; ply < 200; ++ply) {
            MoveList list;
            generate_legal(p, list);
            if (list.empty())
                break;
            const Move m = list.moves[rng() % list.size()];
            nnue::update(p, m, acc, next);
            p.do_move(m);
            acc = next;
            nnue::refresh(p, fresh);
            CHECK(std::memcmp(acc.v, fresh.v, sizeof acc.v) == 0);
            CHECK(nnue::evaluate(acc, p.side_to_move())
                  == nnue::evaluate_scalar(acc, p.side_to_move()));
        }
    }
    auto eval = [](const char* fen) {
        const Position    p = from(fen);
        nnue::Accumulator a;
        nnue::refresh(p, a);
        return nnue::evaluate(a, p.side_to_move());
    };
    CHECK(eval("r3k3/1p3ppp/2n5/8/3P4/5N2/PP3PPP/4K2R w Kq - 0 1")
          == eval("4k2r/pp3ppp/5n2/3p4/8/2N5/1P3PPP/R3K3 b Qk - 0 1"));
    CHECK(eval("rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1") > 300);
}

// Set TITAN_TB_PATH to a directory containing at least the KQvK and KPvK tables.
static void test_tablebases() {
    const char* path = std::getenv("TITAN_TB_PATH");
    if (!path || tb::init(path) < 3) {
        std::cout << "note: TITAN_TB_PATH not set, tablebase tests skipped\n";
        return;
    }
    int score = 0;
    CHECK(tb::probe_wdl(from("4k3/8/8/8/8/8/8/3QK3 w - - 0 1"), score) && score == tb::WIN_SCORE);
    CHECK(tb::probe_wdl(from("4k3/8/8/8/8/8/8/3QK3 b - - 0 1"), score) && score == -tb::WIN_SCORE);
    CHECK(tb::probe_wdl(from("4k3/8/8/8/8/8/4P3/4K3 b - - 0 1"), score));
    // Following the root moves from a won position must deliver mate.
    Position p = from("8/8/8/4k3/8/8/8/3QK3 w - - 0 1");
    for (int ply = 0; ply < 100 && game_result(p) == GameResult::ONGOING; ++ply) {
        Move best;
        CHECK(tb::probe_root(p, best, score));
        if (!best)
            break;
        p.do_move(best);
    }
    CHECK(game_result(p) == GameResult::CHECKMATE);
    tb::init("");
}

// MultiPV gives distinct moves in score order, and extra threads stay correct.
static void test_multipv_and_threads() {
    static Search s;
    Limits        d6;
    d6.depth  = 6;
    s.multiPv = 3;
    std::vector<std::string> firsts;
    s.prepare(d6);
    s.run(Position(), [&](const std::string& line) {
        if (line.find("info depth 6 ") == 0)
            firsts.push_back(line.substr(line.find(" pv ") + 4, 4));
    });
    CHECK(firsts.size() == 3 && firsts[0] != firsts[1] && firsts[1] != firsts[2]
          && firsts[0] != firsts[2]);
    s.multiPv = 1;
    s.threads = 4;
    for (int i = 0; i < 20 / scale; ++i) {
        s.clear();
        Limits d12;
        d12.depth = 12;
        s.prepare(d12);
        CHECK(s.run(from("7k/8/8/8/8/8/R7/1R4K1 w - - 0 1"), {}).score == MATE - 3);
    }
}

// The lone-king rule applies only with mating material and favours the stronger side.
static void test_mop_up() {
    int score = 0, cornered = 0;
    CHECK(evaluate_mop_up(from("4k3/8/8/8/8/8/8/R3K3 w - - 0 1"), score) && score > 2000);
    CHECK(evaluate_mop_up(from("4k3/8/8/8/8/8/8/R3K3 b - - 0 1"), score) && score < -2000);
    CHECK(!evaluate_mop_up(from("4k3/8/8/8/8/8/4P3/4K3 w - - 0 1"), score));
    CHECK(!evaluate_mop_up(from("4k3/8/8/8/8/8/8/2N1K1N1 w - - 0 1"), score));
    // Bishop on a dark square: the a1/h8 corners score higher than a8/h1.
    CHECK(evaluate_mop_up(from("7k/8/5K2/8/8/8/8/2B1N3 w - - 0 1"), cornered));
    CHECK(evaluate_mop_up(from("k7/8/2K5/8/8/8/8/2B1N3 w - - 0 1"), score) && cornered > score);
}

static void test_kbnk() {
    // Longest win in this ending is 33 moves; compare results with the tablebases.
    std::mt19937 rng(5);
    const bool   tables = tb::largest() >= 4;
    int          wins = 0, longest = 0;
    for (int i = 0; i < 4000 / scale; ++i) {
        char board[64] = {};
        int  squares[4];
        bool clash = false;
        for (int k = 0; k < 4; ++k) {
            squares[k] = int(rng() % 64);
            clash |= board[squares[k]] != 0;
            board[squares[k]] = "KBNk"[k];
        }
        if (clash)
            continue;
        std::string fen;
        for (int r = 7; r >= 0; --r) {
            int empty = 0;
            for (int f = 0; f < 8; ++f) {
                if (!board[r * 8 + f]) {
                    ++empty;
                    continue;
                }
                if (empty)
                    fen += char('0' + empty);
                empty = 0;
                fen += board[r * 8 + f];
            }
            if (empty)
                fen += char('0' + empty);
            fen += r ? "/" : "";
        }
        Position p;
        if (p.set(fen + (i & 1 ? " b - - 0 1" : " w - - 0 1")))
            continue;
        CHECK(kbnk::applies(p));
        const auto d = kbnk::distance(p);
        if (d) {
            ++wins;
            longest = std::max(longest, *d);
            CHECK(*d <= 66);
        }
        int score = 0;
        if (tables && tb::probe_wdl(p, score))
            CHECK((score != 0) == d.has_value());
    }
    CHECK(wins > 0 && longest > 30);
}

static void test_book() {
    CHECK(book::broken_lines() == 0);  // every line replays legally
    Position pos;
    for (int gambits = 0; gambits < 2; ++gambits)
        for (std::uint64_t r = 0; r < 40; ++r)
            CHECK(bool(book::probe(pos, gambits != 0, r)));
    CHECK(!pos.set("8/8/4k3/8/8/3QK3/8/8 w - - 0 1"));
    CHECK(!book::probe(pos, false, 0));
    // After 1.e4 e5 the gambit setting chooses a gambit (2.f4, 2.d4 or 2.Nc3 then f4).
    CHECK(!pos.set("rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2"));
    for (std::uint64_t r = 0; r < 40; ++r)
        CHECK(bool(book::probe(pos, true, r)));
}

static void test_uci() {
    std::ostringstream out;
    auto has = [](const std::string& s, const char* what) { return s.find(what) != std::string::npos; };
    // The search prints from its own thread, so read output only after it has
    // been joined: "stop" joins, as does the end of loop().
    auto session = [&](const std::string& input) {
        out.str("");
        Uci uci(out);
        std::istringstream in(input);
        uci.loop(in);
        return out.str();
    };
    CHECK(has(session("uci\nisready\n"), "uciok"));
    CHECK(has(session("go depth 3\n"), "bestmove "));
    CHECK(has(session("go wtime -5 btime 100 winc 0 binc 0\n"), "bestmove "));
    CHECK(has(session("go infinite\n"), "bestmove "));
    CHECK(has(session("go ponder wtime 100 btime 100\nponderhit\n"), "bestmove "));
    CHECK(has(session("go perft 9\nstop\n"), "aborted"));
    CHECK(has(session("setoption name Move Overhead value abc\n"), "not a number"));

    Uci uci(out);
    uci.execute("position startpos moves e2e4 c7c5");
    const std::string good = uci.position().fen();
    CHECK(has(good, "/2p5/4P3/"));
    out.str("");
    uci.execute("position startpos moves e2e5");
    CHECK(has(out.str(), "illegal move"));
    CHECK(uci.position().fen() == good);
    out.str("");
    uci.execute("position fen garbage");
    CHECK(has(out.str(), "invalid FEN"));
    CHECK(uci.position().fen() == good);
    uci.execute("go infinite");
    uci.execute("stop");
    CHECK(has(out.str(), "bestmove "));
    CHECK(!uci.execute("quit"));
}

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    scale = mode == "--quick" ? 10 : 1;
    attacks::init();
    nnue::load_embedded();
    std::cerr << "test_sliders" << std::endl;
    test_sliders();
    std::cerr << "test_invalid_fens" << std::endl;
    test_invalid_fens();
    std::cerr << "test_rules" << std::endl;
    test_rules();
    std::cerr << "test_make_unmake" << std::endl;
    test_make_unmake();
    std::cerr << "test_search" << std::endl;
    test_search();
    std::cerr << "test_tt_and_null" << std::endl;
    test_tt_and_null();
    std::cerr << "test_nnue" << std::endl;
    test_nnue();
    std::cerr << "test_multipv_and_threads" << std::endl;
    test_multipv_and_threads();
    std::cerr << "test_tablebases" << std::endl;
    test_tablebases();
    test_mop_up();
    std::cerr << "test_kbnk" << std::endl;
    test_kbnk();
    std::cerr << "test_book" << std::endl;
    test_book();
    std::cerr << "test_uci" << std::endl;
    test_uci();
    std::cerr << "test_perft" << std::endl;
    test_perft(mode == "--deep");
    std::cout << (failures ? "FAILED " : "OK ") << failures << " failures\n";
    return failures != 0;
}
