#!/usr/bin/env python3
"""Run an engine over an EPD suite (bm, am or dm opcodes) and count solutions.

    pip install chess
    python3 scripts/test_suite.py build/titan suite.epd [--time 1.0]

A diagnostic only: suite scores do not measure playing strength.
"""
import argparse

import chess
import chess.engine


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("engine")
    ap.add_argument("suite", nargs="+")
    ap.add_argument("--time", type=float, default=1.0)
    ap.add_argument("--mate", type=int, help="every position is mate in N")
    args = ap.parse_args()

    with chess.engine.SimpleEngine.popen_uci(args.engine) as engine:
        for path in args.suite:
            solved = total = 0
            with open(path) as f:
                for line in f:
                    if not line.strip() or line.startswith("#"):
                        continue
                    board, ops = chess.Board.from_epd(line)
                    mate = ops.get("dm", args.mate)
                    if not board.is_valid() or board.is_game_over():
                        continue
                    if not (mate or "bm" in ops or "am" in ops):
                        continue
                    result = engine.play(board, chess.engine.Limit(time=args.time),
                                         game=object(), info=chess.engine.INFO_SCORE)
                    total += 1
                    if mate:
                        score = result.info.get("score")
                        found = score.relative.mate() if score else None
                        solved += found is not None and 0 < found <= mate
                    else:
                        good = result.move in ops.get("bm", [result.move])
                        solved += good and result.move not in ops.get("am", [])
            print(f"{path}: {solved}/{total} at {args.time}s per position")


if __name__ == "__main__":
    main()
