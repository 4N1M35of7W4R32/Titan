#!/usr/bin/env python3
"""Check TITAN's tablebase scores against python-chess on random positions.

    python3 scripts/tablebase_test.py build/titan /path/to/syzygy
"""
import random
import sys

import chess
import chess.engine
import chess.syzygy


def main():
    rng = random.Random(5)
    checked = 0
    with chess.syzygy.open_tablebase(sys.argv[2]) as tables, \
            chess.engine.SimpleEngine.popen_uci(sys.argv[1]) as engine:
        engine.configure({"SyzygyPath": sys.argv[2]})
        while checked < 2000:
            board = chess.Board(None)
            squares = rng.sample(range(64), 3)
            pieces = [chess.Piece(chess.KING, True), chess.Piece(chess.KING, False),
                      chess.Piece(rng.choice(range(1, 6)), rng.random() < 0.5)]
            for square, piece in zip(squares, pieces):
                board.set_piece_at(square, piece)
            board.turn = rng.random() < 0.5
            if not board.is_valid() or board.is_game_over():
                continue
            wdl = tables.probe_wdl(board)
            info = engine.analyse(board, chess.engine.Limit(depth=1), game=object())
            score = info["score"].relative.score(mate_score=100000)
            sign = (score > 20000) - (score < -20000)
            want = (wdl == 2) - (wdl == -2)
            if sign != want:
                sys.exit(f"MISMATCH {board.fen()} wdl {wdl} score {score}")
            checked += 1
    print(f"OK: {checked} three-piece positions agree with python-chess")


if __name__ == "__main__":
    main()
