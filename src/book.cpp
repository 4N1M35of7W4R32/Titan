#include "book.h"

#include <sstream>
#include <unordered_map>
#include <vector>

#include "movegen.h"

namespace titan::book {
namespace {

struct Line {
    bool        gambit;
    const char* moves;
};

constexpr Line LINES[] = {
  // Main lines.
  {false, "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 d7d6 c2c3 e8g8"},
  {false, "e2e4 e7e5 g1f3 b8c6 f1b5 g8f6 e1g1 f6e4 d2d4 e4d6 b5c6 d7c6 d4e5 d6f5"},
  {false, "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d3 d7d6 e1g1 e8g8"},
  {false, "e2e4 e7e5 g1f3 g8f6 f3e5 d7d6 e5f3 f6e4 d2d4 d6d5 f1d3 b8c6"},
  {false, "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1e3 e7e5 d4b3 c8e6"},
  {false, "e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e5 d4b5 d7d6"},
  {false, "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 a7a6 f1d3 g8f6 e1g1 d8c7"},
  {false, "e2e4 e7e6 d2d4 d7d5 b1c3 g8f6 c1g5 f8e7 e4e5 f6d7 g5e7 d8e7"},
  {false, "e2e4 e7e6 d2d4 d7d5 e4e5 c7c5 c2c3 b8c6 g1f3 d8b6"},
  {false, "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5 e4g3 f5g6 h2h4 h7h6"},
  {false, "e2e4 c7c6 d2d4 d7d5 e4e5 c8f5 g1f3 e7e6 f1e2 c6c5"},
  {false, "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c1g5 f8e7 e2e3 e8g8 g1f3 h7h6"},
  {false, "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 d5c4 a2a4 c8f5 e2e3 e7e6"},
  {false, "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 e8g8 f1d3 d7d5 g1f3 c7c5"},
  {false, "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3 e8g8 f1e2 e7e5"},
  {false, "d2d4 g8f6 c2c4 g7g6 b1c3 d7d5 c4d5 f6d5 e2e4 d5c3 b2c3 f8g7"},
  {false, "d2d4 g8f6 c2c4 e7e6 g1f3 b7b6 g2g3 c8a6 b2b3 f8b4"},
  {false, "d2d4 d7d5 g1f3 g8f6 c1f4 c7c5 e2e3 b8c6 c2c3 e7e6"},
  {false, "c2c4 e7e5 b1c3 g8f6 g1f3 b8c6 g2g3 d7d5 c4d5 f6d5"},
  {false, "c2c4 c7c5 g1f3 g8f6 b1c3 b8c6 g2g3 g7g6 f1g2 f8g7"},
  {false, "g1f3 d7d5 g2g3 g8f6 f1g2 c7c6 e1g1 c8g4 d2d3 b8d7"},
  // Gambits for White.
  {true, "e2e4 e7e5 f2f4 e5f4 g1f3 g7g5 h2h4 g5g4 f3e5"},
  {true, "e2e4 e7e5 f2f4 e5f4 f1c4 g8f6 b1c3 c7c6"},
  {true, "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 b2b4 c5b4 c2c3 b4a5 d2d4"},
  {true, "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f1c4 g8f6 e4e5 d7d5"},
  {true, "e2e4 e7e5 d2d4 e5d4 c2c3 d4c3 f1c4 c3b2 c1b2"},
  {true, "e2e4 e7e5 b1c3 g8f6 f2f4 d7d5 f4e5 f6e4 g1f3"},
  {true, "e2e4 c7c5 d2d4 c5d4 c2c3 d4c3 b1c3 b8c6 g1f3 d7d6 f1c4"},
  {true, "e2e4 c7c5 b2b4 c5b4 a2a3 d7d5 e4d5 d8d5"},
  {true, "d2d4 d7d5 e2e4 d5e4 b1c3 g8f6 f2f3 e4f3 g1f3"},
  {true, "d2d4 d7d5 c2c4 d5c4 e2e4 e7e5 g1f3 e5d4 f1c4"},
  // Gambits for Black.
  {true, "d2d4 g8f6 c2c4 c7c5 d4d5 b7b5 c4b5 a7a6 b5a6 c8a6"},
  {true, "d2d4 g8f6 c2c4 e7e5 d4e5 f6g4 g1f3 f8c5 e2e3 b8c6"},
  {true, "d2d4 d7d5 c2c4 e7e5 d4e5 d5d4 g1f3 b8c6 g2g3"},
  {true, "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 e8g8 c2c3 d7d5 e4d5 f6d5"},
  {true, "e2e4 e7e5 g1f3 f7f5 f3e5 d8f6 d2d4 d7d6"},
  {true, "d2d4 g8f6 c2c4 c7c5 d4d5 e7e6 g1f3 b7b5"},
  {true, "d2d4 e7e5 d4e5 b8c6 g1f3 d8e7"},
};

struct Entry {
    Move move;
    bool gambit;
};

struct Book {
    std::unordered_map<Key, std::vector<Entry>> moves;
    int broken = 0;

    Book() {
        for (const Line& line : LINES) {
            Position           pos;
            std::istringstream in(line.moves);
            std::string        text;
            while (in >> text) {
                MoveList list;
                generate_legal(pos, list);
                Move found;
                for (Move m : list)
                    if (to_uci(m) == text)
                        found = m;
                if (!found) {
                    ++broken;
                    break;
                }
                moves[pos.key()].push_back({found, line.gambit});
                pos.do_move(found);
            }
        }
    }
};

const Book& instance() {
    static const Book book;
    return book;
}

}  // namespace

Move probe(const Position& pos, bool gambits, std::uint64_t random) {
    const auto it = instance().moves.find(pos.key());
    if (it == instance().moves.end())
        return Move();
    std::vector<Move> chosen;
    for (const Entry& e : it->second)
        if (e.gambit == gambits)
            chosen.push_back(e.move);
    if (chosen.empty())  // no line of the preferred kind goes through here
        for (const Entry& e : it->second)
            chosen.push_back(e.move);
    return chosen[random % chosen.size()];
}

int broken_lines() { return instance().broken; }

}  // namespace titan::book
