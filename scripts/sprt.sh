#!/usr/bin/env bash
# Sequential probability ratio test between two UCI engines.
#
#   scripts/sprt.sh NEW_ENGINE BASE_ENGINE [elo0] [elo1]
#
# Needs fastchess (https://github.com/Disservin/fastchess) and an opening book,
# for example 8moves_v3.pgn from https://github.com/official-stockfish/books.
# Environment: FASTCHESS, BOOK, TC (default 8+0.08), CONCURRENCY (default 2).
set -euo pipefail
[[ $# -ge 2 ]] || { sed -n '2,8p' "$0"; exit 1; }
exec "${FASTCHESS:-fastchess}" \
    -engine cmd="$1" name=new -engine cmd="$2" name=base \
    -each tc="${TC:-8+0.08}" \
    -openings file="${BOOK:?set BOOK to a PGN opening book}" format=pgn order=random \
    -rounds 20000 -games 2 -repeat -concurrency "${CONCURRENCY:-2}" \
    -sprt elo0="${3:-0}" elo1="${4:-10}" alpha=0.05 beta=0.05 \
    -ratinginterval 10 -pgnout file=sprt.pgn
