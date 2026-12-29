#include "position.h"

#include <algorithm>
#include <charconv>
#include <cstring>
#include <sstream>

namespace titan {
namespace {

constexpr const char* PieceChars = "PNBRQKpnbrqk";

struct Zobrist {
    Key psq[12][64], castling[16], epFile[8], side;
    Zobrist() {
        std::uint64_t s = 0x1070372E4A6D1F3BULL;
        auto next       = [&s] {  // splitmix64
            std::uint64_t z = (s += 0x9E3779B97F4A7C15ULL);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        };
        for (auto& piece : psq)
            for (auto& k : piece)
                k = next();
        for (auto& k : castling)
            k = next();
        for (auto& k : epFile)
            k = next();
        side = next();
    }
};

const Zobrist& zobrist() {
    static const Zobrist z;
    return z;
}

// Rights that survive when a piece leaves or arrives on a square.
int castling_mask(Square s) {
    switch (s) {
    case 0 : return ~WHITE_OOO;              // a1
    case 4 : return ~(WHITE_OO | WHITE_OOO);  // e1
    case 7 : return ~WHITE_OO;               // h1
    case 56 : return ~BLACK_OOO;             // a8
    case 60 : return ~(BLACK_OO | BLACK_OOO);  // e8
    case 63 : return ~BLACK_OO;              // h8
    default : return ~0;
    }
}

bool parse_int(const std::string& s, int& out) {
    auto [end, err] = std::from_chars(s.data(), s.data() + s.size(), out);
    return err == std::errc() && end == s.data() + s.size() && out >= 0 && out <= 100000;
}

}  // namespace

Position::Position() {
    attacks::init();
    set(START_FEN);
}

void Position::put(Piece p, Square s) {
    board_[s] = p;
    byColor_[color_of(p)] |= bb(s);
    byType_[type_of(p)] |= bb(s);
    state_.key ^= zobrist().psq[p][s];
}

void Position::remove(Square s) {
    const Piece p = board_[s];
    board_[s]     = NO_PIECE;
    byColor_[color_of(p)] &= ~bb(s);
    byType_[type_of(p)] &= ~bb(s);
    state_.key ^= zobrist().psq[p][s];
}

void Position::relocate(Square from, Square to) {
    const Piece p = board_[from];
    remove(from);
    put(p, to);
}

Bitboard Position::attackers_to(Square s, Bitboard occupied) const {
    return (attacks::PawnAttacks[BLACK][s] & pieces(WHITE, PAWN))
         | (attacks::PawnAttacks[WHITE][s] & pieces(BLACK, PAWN))
         | (attacks::KnightAttacks[s] & byType_[KNIGHT])
         | (attacks::KingAttacks[s] & byType_[KING])
         | (attacks::bishop(s, occupied) & (byType_[BISHOP] | byType_[QUEEN]))
         | (attacks::rook(s, occupied) & (byType_[ROOK] | byType_[QUEEN]));
}

bool Position::ep_is_legal(Square ep, Color capturer) const {
    const Square victim = ep + (capturer == WHITE ? -8 : 8);
    const Square king   = king_square(capturer);
    Bitboard     from   = attacks::PawnAttacks[~capturer][ep] & pieces(capturer, PAWN);
    while (from) {
        const Square   f        = pop_lsb(from);
        const Bitboard occupied = (pieces() ^ bb(f) ^ bb(victim)) | bb(ep);
        if (!(attackers_to(king, occupied) & pieces(~capturer) & ~bb(victim)))
            return true;
    }
    return false;
}

std::optional<std::string> Position::set(const std::string& fen) {
    Position next(*this);
    if (auto error = next.parse(fen))
        return error;
    *this = std::move(next);
    return std::nullopt;
}

std::optional<std::string> Position::parse(const std::string& fen) {
    std::istringstream in(fen);
    std::vector<std::string> f;
    for (std::string token; in >> token;)
        f.push_back(token);
    if (f.size() < 4 || f.size() > 6)
        return "FEN needs 4 to 6 fields";

    std::fill(std::begin(board_), std::end(board_), NO_PIECE);
    std::fill(std::begin(byColor_), std::end(byColor_), 0);
    std::fill(std::begin(byType_), std::end(byType_), 0);
    state_ = State{};
    history_.clear();
    fullmove_ = 1;

    int file = 0, rank = 7;
    for (char c : f[0]) {
        if (c == '/') {
            if (file != 8 || rank == 0)
                return "bad rank layout";
            file = 0;
            --rank;
        } else if (c >= '1' && c <= '8') {
            file += c - '0';
            if (file > 8)
                return "rank too long";
        } else {
            const char* p = std::strchr(PieceChars, c);
            if (!p || !c || file > 7)
                return "bad piece placement";
            put(Piece(p - PieceChars), make_square(file++, rank));
        }
    }
    if (rank != 0 || file != 8)
        return "board is incomplete";

    for (Color c : {WHITE, BLACK}) {
        if (popcount(pieces(c, KING)) != 1)
            return "each side needs exactly one king";
        const int pawns = popcount(pieces(c, PAWN));
        // Every piece beyond the initial set must come from a promoted pawn.
        const int promoted = std::max(0, popcount(pieces(c, KNIGHT)) - 2)
                           + std::max(0, popcount(pieces(c, BISHOP)) - 2)
                           + std::max(0, popcount(pieces(c, ROOK)) - 2)
                           + std::max(0, popcount(pieces(c, QUEEN)) - 1);
        if (pawns + promoted > 8 || popcount(pieces(c)) > 16)
            return "impossible material";
    }
    if (byType_[PAWN] & (RANK_1 | RANK_8))
        return "pawn on first or last rank";

    if (f[1] != "w" && f[1] != "b")
        return "side to move must be w or b";
    side_ = f[1] == "w" ? WHITE : BLACK;

    if (attackers_to(king_square(~side_), pieces()) & pieces(side_))
        return "side not to move is in check";
    if (popcount(checkers()) > 2)
        return "more than two checking pieces";

    if (f[2] != "-")
        for (char c : f[2]) {
            const char* all = "KQkq";
            const char* p   = std::strchr(all, c);
            if (!p || !c)
                return "bad castling field (Chess960 is not supported)";
            const int   i     = int(p - all);
            const Color owner = i < 2 ? WHITE : BLACK;
            const int   home  = owner == WHITE ? 0 : 56;
            if (board_[home + 4] != make_piece(owner, KING)
                || board_[home + (i % 2 ? 0 : 7)] != make_piece(owner, ROOK))
                return "castling right without king and rook at home";
            state_.castling |= 1 << i;
        }

    if (f[3] != "-") {
        const int wantedRank = side_ == WHITE ? 5 : 2;
        if (f[3].size() != 2 || f[3][0] < 'a' || f[3][0] > 'h' || f[3][1] != '1' + wantedRank)
            return "bad en passant square";
        const Square ep    = make_square(f[3][0] - 'a', wantedRank);
        const int    ahead = side_ == WHITE ? -8 : 8;
        if (board_[ep] != NO_PIECE || board_[ep - ahead] != NO_PIECE
            || board_[ep + ahead] != make_piece(~side_, PAWN))
            return "en passant square does not follow a double push";
        if (ep_is_legal(ep, side_))
            state_.ep = ep;
    }

    if (f.size() > 4 && !parse_int(f[4], state_.halfmove))
        return "bad halfmove clock";
    if (f.size() > 5 && !parse_int(f[5], fullmove_))
        return "bad fullmove number";
    fullmove_  = std::max(fullmove_, 1);
    state_.key = compute_key();
    return std::nullopt;
}

std::string Position::fen() const {
    std::string s;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const Piece p = board_[make_square(file, rank)];
            if (p == NO_PIECE) {
                ++empty;
                continue;
            }
            if (empty)
                s += char('0' + empty);
            empty = 0;
            s += PieceChars[p];
        }
        if (empty)
            s += char('0' + empty);
        if (rank)
            s += '/';
    }
    s += side_ == WHITE ? " w " : " b ";
    for (int i = 0; i < 4; ++i)
        if (state_.castling & (1 << i))
            s += "KQkq"[i];
    if (!state_.castling)
        s += '-';
    s += ' ';
    s += state_.ep == NO_SQUARE ? "-" : square_name(state_.ep);
    s += ' ' + std::to_string(state_.halfmove) + ' ' + std::to_string(fullmove_);
    return s;
}

Key Position::compute_key() const {
    const Zobrist& z = zobrist();
    Key k            = 0;
    for (Square s = 0; s < 64; ++s)
        if (board_[s] != NO_PIECE)
            k ^= z.psq[board_[s]][s];
    k ^= z.castling[state_.castling];
    if (state_.ep != NO_SQUARE)
        k ^= z.epFile[file_of(state_.ep)];
    if (side_ == BLACK)
        k ^= z.side;
    return k;
}

void Position::do_move(Move m) {
    history_.push_back(state_);
    history_.back().move = m;

    const Zobrist& z    = zobrist();
    const Color    us   = side_;
    const Square   from = m.from(), to = m.to();
    const int      kind = m.kind();
    const bool     pawn = type_of(board_[from]) == PAWN;
    Piece          captured = NO_PIECE;

    state_.key ^= z.castling[state_.castling];
    if (state_.ep != NO_SQUARE)
        state_.key ^= z.epFile[file_of(state_.ep)];
    state_.ep = NO_SQUARE;

    if (kind == EN_PASSANT) {
        const Square victim = to + (us == WHITE ? -8 : 8);
        captured            = board_[victim];
        remove(victim);
    } else if (board_[to] != NO_PIECE) {
        captured = board_[to];
        remove(to);
    }

    relocate(from, to);
    if (m.is_promotion()) {
        remove(to);
        put(make_piece(us, m.promotion_type()), to);
    } else if (kind == KING_CASTLE)
        relocate(from + 3, from + 1);
    else if (kind == QUEEN_CASTLE)
        relocate(from - 4, from - 1);

    state_.castling &= castling_mask(from) & castling_mask(to);
    state_.key ^= z.castling[state_.castling];

    state_.halfmove = pawn || captured != NO_PIECE ? 0 : state_.halfmove + 1;
    ++state_.sinceNull;
    history_.back().captured = captured;
    side_ = ~us;
    state_.key ^= z.side;
    if (us == BLACK)
        ++fullmove_;

    if (kind == DOUBLE_PUSH && ep_is_legal((from + to) / 2, side_)) {
        state_.ep = (from + to) / 2;
        state_.key ^= z.epFile[file_of(from)];
    }
}

void Position::undo_move() {
    const State    previous = history_.back();
    const Move     m        = previous.move;
    const Color    us       = ~side_;
    const Square   from = m.from(), to = m.to();
    const int      kind = m.kind();

    if (m.is_promotion()) {
        remove(to);
        put(make_piece(us, PAWN), to);
    } else if (kind == KING_CASTLE)
        relocate(from + 1, from + 3);
    else if (kind == QUEEN_CASTLE)
        relocate(from - 1, from - 4);

    relocate(to, from);
    if (previous.captured != NO_PIECE)
        put(previous.captured, kind == EN_PASSANT ? to + (us == WHITE ? -8 : 8) : to);

    side_ = us;
    if (us == BLACK)
        --fullmove_;
    state_          = previous;
    state_.move     = Move();
    state_.captured = NO_PIECE;
    history_.pop_back();
}

void Position::do_null_move() {
    history_.push_back(state_);
    if (state_.ep != NO_SQUARE) {
        state_.key ^= zobrist().epFile[file_of(state_.ep)];
        state_.ep = NO_SQUARE;
    }
    ++state_.halfmove;
    state_.sinceNull = 0;  // positions cannot repeat across a null move
    side_            = ~side_;
    state_.key ^= zobrist().side;
}

void Position::undo_null_move() {
    state_ = history_.back();
    history_.pop_back();
    side_ = ~side_;
}

int Position::repetition_count() const {
    // Only positions since the last capture or pawn move, with the same side to
    // move, can repeat.
    const int n     = int(history_.size());
    const int limit = std::min({state_.halfmove, state_.sinceNull, n});
    int       count = 0;
    for (int back = 4; back <= limit; back += 2)
        if (history_[n - back].key == state_.key)
            ++count;
    return count;
}

bool Position::is_search_repetition(int ply) const {
    const int n     = int(history_.size());
    const int limit = std::min({state_.halfmove, state_.sinceNull, n});
    int       count = 0;
    for (int back = 4; back <= limit; back += 2)
        if (history_[n - back].key == state_.key && (back < ply || ++count == 2))
            return true;
    return false;
}

bool Position::has_insufficient_material() const {
    if (byType_[PAWN] | byType_[ROOK] | byType_[QUEEN])
        return false;
    const Bitboard minors = byType_[KNIGHT] | byType_[BISHOP];
    if (popcount(minors) <= 1)
        return true;
    // Any number of bishops confined to one square colour can never mate.
    return !byType_[KNIGHT]
        && (!(byType_[BISHOP] & DARK_SQUARES) || !(byType_[BISHOP] & ~DARK_SQUARES));
}

}  // namespace titan
