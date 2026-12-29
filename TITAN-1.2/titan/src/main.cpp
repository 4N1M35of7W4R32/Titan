#include <chrono>
#include <cstdio>
#include <iostream>
#include <memory>
#include <string>

#include "datagen.h"
#include "nnue.h"
#include "search.h"
#include "uci.h"

namespace {

// Fixed move-generation benchmark, used to compare builds and to profile.
int bench() {
    static const char* fens[] = {
      titan::START_FEN,
      "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
      "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"};
    static const int depths[] = {6, 5, 7};
    std::uint64_t total = 0;
    const auto    start = std::chrono::steady_clock::now();
    for (int i = 0; i < 3; ++i) {
        titan::Position pos;
        if (pos.set(fens[i]))
            return 1;
        total += titan::perft(pos, depths[i]);
    }
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("nodes %llu seconds %.3f nps %.0f\n", static_cast<unsigned long long>(total), s,
                double(total) / s);
    return 0;
}

// Fixed-depth search over set positions: a determinism check and NPS measure.
int bench_search(int depth, int threads) {
    static const char* fens[] = {
      titan::START_FEN,
      "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
      "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
      "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
      "2r3k1/pp3ppp/2n1b3/3p4/3P4/2PB1N2/P4PPP/R5K1 w - - 0 20",
      "8/5pk1/6p1/8/3R4/6P1/5PKP/1r6 w - - 0 40"};
    auto search     = std::make_unique<titan::Search>();
    search->threads = threads;
    search->tt.resize(64);
    std::uint64_t total = 0;
    const auto    start = std::chrono::steady_clock::now();
    for (const char* fen : fens) {
        titan::Position pos;
        if (pos.set(fen))
            return 1;
        titan::Limits limits;
        limits.depth = depth;
        search->clear();
        search->prepare(limits);
        total += search->run(pos, {}).nodes;
    }
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("eval %s depth %d threads %d nodes %llu seconds %.3f nps %.0f\n",
                titan::nnue::loaded() ? titan::nnue::kernel_name() : "handcrafted", depth, threads,
                static_cast<unsigned long long>(total), s, double(total) / s);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    titan::attacks::init();
    titan::nnue::load_embedded();
    if (argc > 1 && std::string(argv[1]) == "bench")
        return argc > 2 && std::string(argv[2]) == "search"
                 ? bench_search(argc > 3 ? std::stoi(argv[3]) : 12, argc > 4 ? std::stoi(argv[4]) : 1)
                 : bench();
    if (argc == 6 && std::string(argv[1]) == "datagen")
        return titan::datagen(argv[2], std::stoi(argv[3]), std::stoull(argv[4]),
                              std::stoull(argv[5]));
    titan::Uci uci(std::cout);
    uci.loop(std::cin);
    return 0;
}
