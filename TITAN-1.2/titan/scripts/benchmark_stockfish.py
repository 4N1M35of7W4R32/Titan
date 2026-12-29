#!/usr/bin/env python3
"""Play TITAN against a Stockfish binary with fastchess and report the result.

    python scripts/benchmark_stockfish.py --titan bin/titan.exe \
        --stockfish path/to/stockfish.exe --fastchess path/to/fastchess.exe \
        --book path/to/8moves_v3.pgn

Download the official release from https://stockfishchess.org/download/,
fastchess from https://github.com/Disservin/fastchess and a book from
https://github.com/official-stockfish/books. Use --sf-option to handicap
Stockfish, e.g. --sf-option UCI_LimitStrength=true --sf-option UCI_Elo=2000,
or --sf-nodes 1000. Handicapped results say nothing about full strength.
"""
import argparse
import datetime
import hashlib
import platform
import subprocess
import sys


def checksum(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()[:16]


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("titan", "stockfish", "fastchess", "book"):
        ap.add_argument(f"--{name}", required=True)
    ap.add_argument("--games", type=int, default=200)
    ap.add_argument("--tc", default="10+0.1")
    ap.add_argument("--hash", type=int, default=64)
    ap.add_argument("--threads", type=int, default=1)
    ap.add_argument("--concurrency", type=int, default=2)
    ap.add_argument("--sf-option", action="append", default=[])
    ap.add_argument("--sf-nodes", type=int)
    ap.add_argument("--pgn", default="stockfish-match.pgn")
    args = ap.parse_args()

    common = [f"option.Threads={args.threads}", f"option.Hash={args.hash}"]
    stockfish = ["-engine", f"cmd={args.stockfish}", "name=Stockfish"]
    stockfish += [f"option.{o}" for o in args.sf_option]
    if args.sf_nodes:
        stockfish.append(f"nodes={args.sf_nodes}")
    command = [args.fastchess, "-engine", f"cmd={args.titan}", "name=TITAN", *stockfish,
               "-each", f"tc={args.tc}", *common,
               "-openings", f"file={args.book}", "format=pgn", "order=random",
               "-rounds", str(max(1, args.games // 2)), "-games", "2", "-repeat",
               "-concurrency", str(args.concurrency), "-recover",
               "-ratinginterval", "20", "-pgnout", f"file={args.pgn}"]
    print(f"date {datetime.date.today()}  machine {platform.processor() or platform.machine()}")
    print(f"titan sha256 {checksum(args.titan)}  stockfish sha256 {checksum(args.stockfish)}")
    print(" ".join(command), flush=True)
    return subprocess.call(command)


if __name__ == "__main__":
    sys.exit(main())
