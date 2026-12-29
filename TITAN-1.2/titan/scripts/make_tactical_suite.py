#!/usr/bin/env python3
"""Build a tactical EPD suite: positions from PGN games in which a referee engine
finds one move at least 200 centipawns better than every other.

    python3 scripts/make_tactical_suite.py referee games.pgn out.epd [count]
"""
import random
import sys

import chess
import chess.engine
import chess.pgn


def main():
    referee, pgn, out = sys.argv[1:4]
    count = int(sys.argv[4]) if len(sys.argv) > 4 else 100
    positions = []
    with open(pgn) as f:
        while game := chess.pgn.read_game(f):
            board = game.board()
            for ply, move in enumerate(game.mainline_moves()):
                if ply > 12 and ply % 3 == 0 and board.legal_moves.count() > 3:
                    positions.append(board.copy(stack=False))
                board.push(move)
    random.Random(7).shuffle(positions)
    found = 0
    with chess.engine.SimpleEngine.popen_uci(referee) as engine, open(out, "w", buffering=1) as sink:
        for board in positions:
            if found >= count:
                break
            a, b = engine.analyse(board, chess.engine.Limit(depth=14), multipv=2, game=object())[:2]
            first = a["score"].relative.score(mate_score=10000)
            second = b["score"].relative.score(mate_score=10000)
            # A single clearly best move that wins or saves material, not a lost cause.
            if first - second >= 200 and first > -100 and second < 300:
                sink.write(f'{board.epd()} bm {board.san(a["pv"][0])};\n')
                found += 1
    print(f"wrote {found} positions to {out}")


if __name__ == "__main__":
    main()
