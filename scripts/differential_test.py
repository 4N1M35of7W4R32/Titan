#!/usr/bin/env python3
"""Cross-check TITAN's legal moves against python-chess on random game positions.

Usage: pip install chess; python3 scripts/differential_test.py build/titan [positions]
"""
import random
import subprocess
import sys

import chess


def main():
    engine = sys.argv[1]
    wanted = int(sys.argv[2]) if len(sys.argv) > 2 else 20000
    rng = random.Random(2026)
    proc = subprocess.Popen([engine], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    checked = 0
    while checked < wanted:
        board = chess.Board()
        history = []
        while checked < wanted and not board.is_game_over() and len(history) < 250:
            proc.stdin.write("position startpos moves " + " ".join(history) + "\ngo perft 1\n")
            proc.stdin.flush()
            ours = set()
            while True:
                line = proc.stdout.readline().strip()
                if not line:
                    sys.exit("engine closed its output")
                if line.startswith("info string perft depth"):
                    break
                if line.startswith("info string"):
                    sys.exit(line)
                ours.add(line.split(":")[0])
            theirs = {m.uci() for m in board.legal_moves}
            if ours != theirs:
                sys.exit(f"MISMATCH {board.fen()}\nextra {ours - theirs}\nmissing {theirs - ours}")
            checked += 1
            move = rng.choice(sorted(theirs))
            board.push_uci(move)
            history.append(move)
    proc.stdin.write("quit\n")
    proc.stdin.flush()
    proc.wait()
    print(f"OK: {checked} positions, identical legal move sets")


if __name__ == "__main__":
    main()
