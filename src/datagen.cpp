#include "datagen.h"

#include <cstdio>
#include <fstream>
#include <random>
#include <vector>

#include "search.h"

namespace titan {
namespace {

// 70 bytes, read by tools/train.py. Everything is from White's point of view.
struct Record {
    std::uint16_t feature[32];  // (colour * 6 + type) * 64 + square
    std::uint8_t  count, sideToMove;
    std::int16_t  score;
    std::uint8_t  result;  // 0 Black won, 1 draw, 2 White won
    std::uint8_t  padding;
};
static_assert(sizeof(Record) == 70);

}  // namespace

int datagen(const std::string& path, int games, std::uint64_t nodes, std::uint64_t seed) {
    std::ofstream out(path, std::ios::binary);
    if (!out)
        return 1;
    std::mt19937_64 rng(seed);
    auto            search = std::make_unique<Search>();
    search->tt.resize(8);
    Limits limits;
    limits.nodes      = nodes;
    std::size_t total = 0;

    for (int game = 0; game < games; ++game) {
        Position pos;
        // Random opening moves give every game a different start.
        const int randomPlies = 8 + int(rng() & 1);
        for (int i = 0; i < randomPlies; ++i) {
            MoveList list;
            generate_legal(pos, list);
            if (list.empty())
                break;
            pos.do_move(list.moves[rng() % list.size()]);
        }
        search->clear();

        std::vector<Record> records;
        int                 result = 1, decided = 0;
        for (int ply = 0; ply < 400; ++ply) {
            const GameResult state = game_result(pos);
            if (state != GameResult::ONGOING) {
                if (state == GameResult::CHECKMATE)
                    result = pos.side_to_move() == WHITE ? 0 : 2;
                break;
            }
            search->prepare(limits);
            const SearchResult r     = search->run(pos, {});
            const int          white = pos.side_to_move() == WHITE ? r.score : -r.score;
            if (ply == 0 && std::abs(white) > 600)
                break;  // the random opening was lopsided

            // Adjudicate games that are clearly decided.
            decided = std::abs(white) >= 2000 ? decided + 1 : 0;
            if (decided >= 4) {
                result = white > 0 ? 2 : 0;
                break;
            }
            const bool quiet = !pos.in_check() && r.best.kind() != CAPTURE
                            && r.best.kind() != EN_PASSANT && !r.best.is_promotion()
                            && std::abs(white) < 3000;
            if (quiet) {
                Record   rec{};
                Bitboard b = pos.pieces();
                while (b) {
                    const Square s             = pop_lsb(b);
                    rec.feature[rec.count++] = std::uint16_t(pos.piece_on(s) * 64 + s);
                }
                rec.sideToMove = std::uint8_t(pos.side_to_move());
                rec.score      = std::int16_t(white);
                records.push_back(rec);
            }
            pos.do_move(r.best);
        }
        for (Record& rec : records)
            rec.result = std::uint8_t(result);
        out.write(reinterpret_cast<const char*>(records.data()),
                  std::streamsize(records.size() * sizeof(Record)));
        total += records.size();
        if ((game + 1) % 500 == 0) {
            out.flush();
            std::printf("games %d positions %zu\n", game + 1, total);
            std::fflush(stdout);
        }
    }
    return out ? 0 : 1;
}

}  // namespace titan
