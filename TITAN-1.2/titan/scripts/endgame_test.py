#!/usr/bin/env python3
"""Can the engine, without tablebases, convert won endgames against itself?

    python3 scripts/endgame_test.py build/titan /path/to/syzygy

Tablebases are used only to pick winning start positions.
"""
import random
import sys

import chess
import chess.engine
import chess.syzygy

CASES = {"KQvK": "Q", "KRvK": "R", "KPvK": "P", "KBBvK": "BB", "KBNvK": "BN"}


def main():
    rng = random.Random(3)
    with chess.syzygy.open_tablebase(sys.argv[2]) as tables, \
            chess.engine.SimpleEngine.popen_uci(sys.argv[1]) as engine:
        for name, extra in CASES.items():
            won = played = 0
            while played < 10:
                board = chess.Board(None)
                symbols = ["K", "k", *extra]
                for square, symbol in zip(rng.sample(range(64), len(symbols)), symbols):
                    board.set_piece_at(square, chess.Piece.from_symbol(symbol))
                if not board.is_valid() or board.is_game_over() or tables.probe_wdl(board) != 2:
                    continue
                played += 1
                game = object()
                while not board.is_game_over(claim_draw=True):
                    board.push(engine.play(board, chess.engine.Limit(time=0.2), game=game).move)
                won += board.result(claim_draw=True) == "1-0"
            print(f"{name}: converted {won}/{played}", flush=True)


if __name__ == "__main__":
    main()
