TITAN is a UCI chess engine written from scratch in C++20 with AI assistance (Claude).

## Changes since 1.2

**Search**
- Added razoring, history pruning, ProbCut and correction history
- Deeper late-move reductions, and faster hash cutoffs
- Always completes one full ply, even with tiny node limits

**Evaluation and endgames**
- Network retrained on about 27.8 million positions (previously 15.8 million)
- Exact play with king, bishop and knight against a lone king

**Openings**
- New built-in book: `OwnBook` option
- New `Gambits` option (needs OwnBook); both are off by default

## Strength

100 games per opponent, 8s + 0.08s per move:

| Opponent | W / L / D | Score |
|---|---|---|
| TITAN 1.2 | 51 / 11 / 38 | 70% |
| Stockfish 16, UCI_Elo 2800 | 51 / 26 / 23 | 63% |
| Stockfish 16, UCI_Elo 3000 | 28 / 43 / 29 | 43% |
| Stockfish 16, UCI_Elo 3190 | 17 / 63 / 20 | 27% |

Roughly 2950 on Stockfish 16's limited-strength scale. This is not a CCRL rating.

## Download

`titan.exe` is for 64-bit Windows and needs a CPU with POPCNT (AVX2 is used if present).
Add it to your chess program as a UCI engine. The network is built in.

## Known limitations

- No Chess960 support
- The opening book is small
- Windows build tested under Wine
