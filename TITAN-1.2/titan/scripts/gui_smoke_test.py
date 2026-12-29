#!/usr/bin/env python3
"""Drive TITAN through python-chess's UCI client, as a GUI would.

Usage: pip install chess; python3 scripts/gui_smoke_test.py <engine command...>
"""
import sys

import chess
import chess.engine


def main():
    with chess.engine.SimpleEngine.popen_uci(sys.argv[1:], timeout=30) as engine:
        for game in range(4):
            board = chess.Board()
            while not board.is_game_over(claim_draw=True):
                result = engine.play(board, chess.engine.Limit(time=0.05), game=game)
                assert result.move in board.legal_moves, (board.fen(), result.move)
                board.push(result.move)
        with engine.analysis(chess.Board()) as analysis:  # go infinite / stop
            analysis.stop()
            assert analysis.wait().move is not None
    print("OK: 4 complete games and one infinite analysis")


if __name__ == "__main__":
    main()
