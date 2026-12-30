#include "uci.h"

#include "book.h"

#include "eval.h"
#include "tb.h"

#include <algorithm>
#include <chrono>
#include <iostream>

namespace titan {

void Uci::send(const std::string& text) {
    std::lock_guard lock(outMutex_);
    out_ << text << std::endl;
}

void Uci::stop_worker() {
    stop_        = true;
    search_.stop = true;
    if (worker_.joinable())
        worker_.join();
    stop_ = false;
}

bool Uci::execute(const std::string& line) {
    std::istringstream args(line);
    std::string        command;
    args >> command;

    if (command == "uci")
        send("id name TITAN 1.3\nid author TITAN project\n"
             "option name Threads type spin default 1 min 1 max 256\n"
             "option name MultiPV type spin default 1 min 1 max 256\n"
             "option name UseNNUE type check default true\n"
             "option name EvalFile type string default <embedded>\n"
             "option name SyzygyPath type string default <empty>\n"
             "option name Hash type spin default 16 min 1 max 4096\n"
             "option name Clear Hash type button\n"
             "option name Move Overhead type spin default 30 min 0 max 5000\n"
             "option name Ponder type check default false\n"
             "option name OwnBook type check default false\n"
             "option name Gambits type check default false\nuciok");
    else if (command == "isready")
        send("readyok");
    else if (command == "ucinewgame") {
        stop_worker();
        pos_.set(START_FEN);
        search_.clear();
    } else if (command == "position") {
        stop_worker();
        set_position(args);
    } else if (command == "go") {
        stop_worker();
        go(args);
    } else if (command == "stop")
        stop_worker();  // the search thread prints bestmove on its way out
    else if (command == "ponderhit")
        search_.ponderhit();
    else if (command == "setoption")
        set_option(args);
    else if (command == "eval") {  // static evaluation, from the side to move
        std::string line = "info string handcrafted " + std::to_string(evaluate(pos_));
        if (nnue::loaded()) {
            nnue::Accumulator acc;
            nnue::refresh(pos_, acc);
            line += " nnue " + std::to_string(nnue::evaluate(acc, pos_.side_to_move()));
        }
        send(line);
    } else if (command == "d")
        send("info string fen " + pos_.fen());
    else if (command == "quit") {
        stop_worker();
        return false;
    } else if (!command.empty())
        send("info string unknown command: " + command);
    return true;
}

void Uci::loop(std::istream& in) {
    for (std::string line; std::getline(in, line);)
        if (!execute(line))
            return;
    // End of input without "quit": finish bounded work, abort unbounded.
    if (limits_.infinite || search_.pondering)
        stop_worker();
    else if (worker_.joinable())
        worker_.join();
}

void Uci::set_int(const std::string& value, int& out, int low, int high) {
    try {
        out = std::clamp(std::stoi(value), low, high);
    } catch (const std::exception&) {
        send("info string error: not a number: " + value);
    }
}

void Uci::set_option(std::istringstream& args) {
    std::string token, name, value;
    args >> token;  // "name"
    while (args >> token && token != "value")
        name += (name.empty() ? "" : " ") + token;
    std::getline(args >> std::ws, value);  // paths may contain spaces
    while (!value.empty() && (value.back() == '\r' || value.back() == ' '))
        value.pop_back();

    stop_worker();  // options never change under a running search
    if (name == "Move Overhead")
        set_int(value, moveOverhead_, 0, 5000);
    else if (name == "OwnBook")
        ownBook_ = value == "true";
    else if (name == "Gambits")
        gambits_ = value == "true";
    else if (name == "Threads")
        set_int(value, search_.threads, 1, 256);
    else if (name == "MultiPV")
        set_int(value, search_.multiPv, 1, 256);
    else if (name == "Hash") {
        int mb = 16;
        set_int(value, mb, 1, 4096);
        if (!search_.tt.resize(std::size_t(mb)))
            send("info string error: not enough memory for that Hash size");
    } else if (name == "Clear Hash")
        search_.clear();
    else if (name == "UseNNUE")
        search_.useNnue = value == "true";
    else if (name == "EvalFile") {
        if (value == "<embedded>")
            nnue::load_embedded();
        else if (!nnue::load_file(value))
            send("info string error: cannot load network " + value);
        search_.clear();
    } else if (name == "SyzygyPath") {
        const int pieces = tb::init(value == "<empty>" ? "" : value);
        send("info string tablebases up to " + std::to_string(pieces) + " pieces");
        search_.clear();
    } else if (name != "Ponder")  // pondering is driven entirely by "go ponder"
        send("info string unknown option: " + name);
}

void Uci::set_position(std::istringstream& args) {
    std::string token, fen;
    args >> token;
    if (token == "startpos") {
        fen = START_FEN;
        args >> token;
    } else if (token == "fen") {
        token.clear();
        for (std::string part; args >> part;) {
            if (part == "moves") {
                token = part;
                break;
            }
            fen += part + ' ';
        }
    } else {
        send("info string error: expected startpos or fen");
        return;
    }

    // Build on a copy so that a bad command never leaves a half-applied position.
    Position next;
    if (auto error = next.set(fen)) {
        send("info string error: invalid FEN: " + *error);
        return;
    }
    if (token == "moves")
        for (std::string text; args >> text;) {
            const Move m = parse_uci_move(next, text);
            if (!m) {
                send("info string error: illegal move " + text);
                return;
            }
            next.do_move(m);
        }
    pos_ = std::move(next);
}

void Uci::go(std::istringstream& args) {
    Limits      limits;
    std::string token;
    bool        readingMoves = false;
    auto number = [&args] {
        std::int64_t v = 0;
        if (!(args >> v)) {
            args.clear();
            return std::int64_t(0);
        }
        return std::clamp<std::int64_t>(v, 0, 1000000000000);
    };
    auto ms = [&number] { return int(std::min<std::int64_t>(number(), 1000000000)); };

    while (args >> token) {
        if (readingMoves) {
            if (const Move m = parse_uci_move(pos_, token)) {
                limits.searchmoves.push_back(m);
                continue;
            }
            readingMoves = false;
        }
        if (token == "perft") {
            const int depth = ms();
            if (depth < 1 || depth > 12) {
                send("info string error: perft depth must be 1..12");
                return;
            }
            limits_ = Limits{};
            search_.pondering = false;
            worker_ = std::thread(&Uci::run_perft, this, pos_, depth);
            return;
        }
        if (token == "searchmoves")
            readingMoves = true;
        else if (token == "depth")
            limits.depth = std::max(1, ms());
        else if (token == "nodes")
            limits.nodes = std::uint64_t(std::max<std::int64_t>(1, number()));
        else if (token == "movetime")
            limits.movetime = std::max(1, ms());
        else if (token == "mate")
            limits.mate = std::clamp(ms(), 1, MAX_PLY / 2);
        else if (token == "wtime" || token == "btime") {
            limits.time[token[0] == 'w' ? WHITE : BLACK] = ms();  // negative clocks read as 0
            limits.timed = true;
        } else if (token == "winc" || token == "binc")
            limits.inc[token[0] == 'w' ? WHITE : BLACK] = ms();
        else if (token == "movestogo")
            limits.movestogo = ms();
        else if (token == "infinite")
            limits.infinite = true;
        else if (token == "ponder")
            limits.ponder = true;
    }
    limits_ = limits;
    // Play from the book only in an ordinary game search.
    if (ownBook_ && !limits.infinite && !limits.ponder && !limits.depth && !limits.nodes
        && !limits.mate && limits.searchmoves.empty()) {
        const auto seed = std::uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
        if (const Move m = book::probe(pos_, gambits_, (seed * 0x9E3779B97F4A7C15ULL) >> 32)) {
            send("info string book move");
            send("bestmove " + to_uci(m));
            return;
        }
    }
    search_.prepare(limits);  // before the thread starts, so "stop" cannot be lost
    worker_ = std::thread(&Uci::run_search, this, pos_);
}

void Uci::run_search(Position pos) {
    const SearchResult r =
      search_.run(std::move(pos), [this](const std::string& s) { send(s); }, moveOverhead_);
    // UCI forbids answering "go infinite" or "go ponder" before being told to.
    while (!search_.stop && (limits_.infinite || search_.pondering))
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    std::string line = "bestmove " + to_uci(r.best);
    if (r.ponder)
        line += " ponder " + to_uci(r.ponder);
    send(line);
}

void Uci::run_perft(Position pos, int depth) {
    const auto start = std::chrono::steady_clock::now();
    MoveList   list;
    generate_legal(pos, list);
    std::uint64_t total = 0;
    for (Move m : list) {
        pos.do_move(m);
        const std::uint64_t nodes = perft(pos, depth - 1, &stop_);
        pos.undo_move();
        if (stop_) {
            send("info string perft aborted");
            return;
        }
        total += nodes;
        send(to_uci(m) + ": " + std::to_string(nodes));
    }
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    send("info string perft depth " + std::to_string(depth) + " nodes " + std::to_string(total)
         + " time " + std::to_string(std::uint64_t(s * 1000)) + " nps "
         + std::to_string(std::uint64_t(double(total) / std::max(s, 1e-9))));
}

}  // namespace titan
