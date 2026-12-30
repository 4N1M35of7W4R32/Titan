# Performance and testing report (26–30 December 2026)

## Summary

- TITAN 1.3 adds four search changes, a network retrained on 27.8 million positions, exact
  bishop and knight mating, and an optional opening book with gambits.
- Against 1.2 it scored 70% (51 wins, 11 losses, 38 draws).
- On Stockfish 16's limited-strength scale it measures roughly **2950** at 8+0.08 (1.2:
  2850). This is **not a rating**. The target of 3100 was **not reached**.
- TITAN is still far weaker than full-strength Stockfish. Stockfish 19 was not tested here.

## Version 1.3 (alpha = beta = 0.05, bounds 0 and 15)

| Change | Time control | Games | W / L / D | Elo ± 95% | Result |
|---|---|---|---|---|---|
| Razoring and history pruning, ProbCut, correction history with 50-move scaling, deeper reductions, tested together | 5+0.05 | 374 | 114 / 61 / 199 | 50 ± 24 | accepted |
| New layout (4 king buckets, 8 outputs), 128 units | 8+0.08 | 800 | 217 / 200 / 383 | 7 ± 18 | stopped, not proven, **not used** |
| New layout, 256 units | 8+0.08 | 160 | 36 / 64 / 60 | -61 ± 40 | stopped, **not used** |
| Previous layout retrained on 27.8 million positions | 8+0.08 | 216 | 87 / 27 / 102 | 99 ± 34 | accepted |

The four search changes were not tested one by one, so their separate values are unknown.
The new data is 12 million positions at 5,000 nodes per move from the improved search.

### Benchmarks of 1.3 (8+0.08, 64 MB hash, 100 games each, book off)

| Opponent | W / L / D | TITAN 1.3 score | Implied level |
|---|---|---|---|
| TITAN 1.2 | 51 / 11 / 38 | 70% | self-play, overstates gains |
| Stockfish 16, UCI_Elo 2800 | 51 / 26 / 23 | 63% | about 2890 |
| Stockfish 16, UCI_Elo 3000 | 28 / 43 / 29 | 43% | about 2950 |
| Stockfish 16, UCI_Elo 3190 | 17 / 63 / 20 | 27% | about 3020 |

Each figure has an uncertainty of roughly 60 to 70 points.

### Opening book and gambits

`OwnBook` and `Gambits` are off by default. In 40 games between the book with gambits and
the book without, the gambit side won 6, lost 9 and drew 25 (-26 ± 75). That is too few
games to say what gambits cost.

### Other checks of 1.3

Unit tests on Linux and on Windows under Wine, sanitizer quick run, 10,000-position move
comparison with python-chess, game smoke test of the Windows build, 59 of 60 tactics, and
10 of 10 conversions in each of K+Q, K+R, K+P, K+B+B and K+B+N (K+B+N was 25 of 30 in 1.2;
it now comes from a computed table). With very small node limits the search now always
finishes one full ply. Chess960 is still not supported.

## Summary of version 1.2

- TITAN 1.2 adds three search techniques and a new network trained on 15.8 million
  positions. In a direct match with 1.1: 62 wins, 5 losses, 33 draws.
- TITAN is **still far weaker than full-strength Stockfish**. The only full-strength match
  was played by 1.0 (0 wins, 19 losses, 1 draw against Stockfish 16).
- **Stockfish 19 was not tested here.** Its network file could not be downloaded in the
  build environment.
- On Stockfish 16's limited-strength scale 1.2 scored roughly like a setting of 2850 at
  this very fast time control (1.1: about 2750). This is **not a rating**.

## Version 1.2 (8+0.08 unless stated, alpha = beta = 0.05)

| Change | Time control | Games | W / L / D | Elo ± 95% | Result |
|---|---|---|---|---|---|
| Exchange evaluation (capture ordering and pruning) | 5+0.05 | 186 | 79 / 23 / 84 | 108 ± 36 | accepted |
| Capture and continuation history | 5+0.05 | 666 | 185 / 130 / 351 | 29 ± 17 | accepted |
| Singular extensions | 8+0.08 | 372 | 111 / 60 / 201 | 48 ± 23 | accepted |
| Improving flag and internal reductions | 5+0.05 | 760 | 166 / 143 / 451 | 11 ± 16 | stopped, not proven, **left off** |
| Network trained on 15.8 million positions | 8+0.08 | 184 | 82 / 25 / 77 | 111 ± 36 | accepted |

All SPRT bounds were elo0 = 0, elo1 = 15. All of these games ended normally. The new data
is 6.2 million positions from games at 4,000 nodes per move by the improved search with
1.1's network, added to the earlier 9.7 million. Settings are in `net/titan.nnue.json`.

### Benchmarks of 1.2 (64 MB hash)

| Opponent | Games | W / L / D | TITAN 1.2 score |
|---|---|---|---|
| TITAN 1.1 | 100 | 62 / 5 / 33 | 79% |
| Stockfish 16, UCI_Elo 2800 | 100 | 40 / 34 / 26 | 53% |
| Stockfish 16, UCI_Elo 3000 | 100 | 16 / 57 / 27 | 30% |
| Stockfish 16, UCI_Elo 3190 (its highest) | 100 | 4 / 78 / 18 | 13% |

The match against 1.1 implies about +225 Elo, but self-play overstates gains: against
Stockfish the measured gain was about 100. A 20-game match by the owner put 1.1 at 8 out
of 20 against the Orion engine; 1.2 has not been played against it.

**Other checks of 1.2:** 59 of 60 tactics. Lone-king endings at 0.2 s per move over 30
positions each: K+Q 30 of 30, K+B+N 25 of 30 (1.1: 30 and 24). In a run of 10 per ending,
K+R, K+P and K+B+B converted all 10. K+B+N is still unreliable. Without a tablebase the
engine can fail to mate in time.

The sections below describe versions 1.0 and 1.1.

## Conditions

Shared 2-vCPU Xeon at 2.1 GHz, GCC 13, fastchess `c8c9f16`, openings from
`8moves_v3.pgn` played with both colours. No pondering. Running two games at once, or
two search processes, gives only about 1.37x the throughput of one on this machine.

## Feature tests (SPRT, alpha = beta = 0.05)

Each feature against the accepted version before it, 4+0.04, elo0 = 0, elo1 = 20.
Elo values are self-play estimates from tests that stop early; they overstate gains.

| Feature | Games | W / L / D | Elo ± 95% | Pentanomial | Result |
|---|---|---|---|---|---|
| Quiescence (8+0.08, elo1 = 10) | 168 | 150 / 10 / 8 | 417 ± 108 | 2, 0, 6, 8, 68 | accepted |
| Transposition table | 120 | 77 / 22 / 21 | 172 ± 63 | 1, 6, 16, 11, 26 | accepted |
| PVS and aspiration windows | 514 | 213 / 157 / 144 | 38 ± 25 | 22, 41, 93, 61, 40 | accepted |
| Null-move pruning | 154 | 83 / 33 / 38 | 117 ± 46 | 3, 5, 28, 21, 20 | accepted |
| Late move reductions | 160 | 83 / 31 / 46 | 117 ± 46 | 4, 6, 23, 28, 19 | accepted |
| Shallow pruning | 220 | 103 / 48 / 69 | 89 ± 44 | 7, 21, 22, 30, 30 | accepted |
| Check extension | 386 | 153 / 98 / 135 | 50 ± 30 | 16, 38, 50, 53, 36 | accepted |
| Stability time management | 640 | 214 / 160 / 266 | 29 ± 21 | 16, 80, 98, 86, 40 | accepted |

## Network (8+0.08, against the hand-written evaluation)

| Network | Games | W / L / D | Elo ± 95% | Result |
|---|---|---|---|---|
| v1: result weight 0.4 | 86 | 10 / 66 / 10 | −270 ± 88 | **rejected** |
| v2: weight 0.1, mirrored data, calibrated scale | 116 | 74 / 15 / 27 | 195 ± 57 | accepted |

Training data: 18,000 self-play games at 4,000 nodes per move, about 1.45 million
positions (2.9 million with mirroring), labelled by TITAN's own search. v1's scores were
inflated (mean error 222 centipawns on unseen positions; v2: 67). Settings and data
hashes are in `net/titan.nnue.json`. The data itself (about 100 MB) is not shipped.

All games in the tests above ended normally: no time losses, illegal moves or crashes.

## Second network (1.1, 8+0.08)

Training data: the first 18,000 games plus 100,000 games generated with 1.0, all at 4,000
nodes per move, 9,676,468 positions in total. Each position is mirrored at random during
training. Settings and data hashes are in `net/titan.nnue.json`. The data is not shipped.

| Match | Games | W / L / D | Elo ± 95% | SPRT bounds | Result |
|---|---|---|---|---|---|
| New 128-unit network against 1.0 | 88 | 69 / 3 / 16 | 338 ± 90 | 0, 20 | accepted |
| 256-unit network against the new 128 | 298 | 70 / 121 / 107 | −60 ± 31 | 0, 15 | **rejected** |

The 256-unit network had the lower training error but searches about 17% more slowly.
It might compare better at long time controls; that was not tested.

## Benchmarks of 1.1 (8+0.08, 64 MB hash)

| Opponent | Games | W / L / D | TITAN 1.1 score |
|---|---|---|---|
| TITAN 1.0 | 88 | 69 / 3 / 16 | 88% |
| Stockfish 16, UCI_Elo 2800 | 60 | 21 / 26 / 13 | 46% |
| Stockfish 16, UCI_Elo 3000 | 60 | 5 / 44 / 11 | 18% |
| Stockfish 16, UCI_Elo 3190 (its highest) | 60 | 1 / 50 / 9 | 9% |

## Benchmarks of 1.0 (8+0.08, 64 MB hash)

| Opponent | Games | W / L / D | TITAN score |
|---|---|---|---|
| Phase 2 TITAN | 60 | 60 / 0 / 0 | 100% |
| Stockfish 16, full strength | 20 | 0 / 19 / 1 | 2.5% |
| Stockfish 16, UCI_Elo 2000 | 60 | 56 / 4 / 0 | 93% |
| Stockfish 16, UCI_Elo 2400 | 60 | 35 / 16 / 9 | 66% |
| Stockfish 16, UCI_Elo 2800 | 60 | 7 / 48 / 5 | 16% |

The runner warned about mismatched PV lines in Stockfish 16's output (none from TITAN).

## Search, threads and memory

| Measure | Value |
|---|---|
| Average depth in games | TITAN about 12; limited Stockfish 16 20–24 |
| Search speed, depth-13 bench, 1 thread (1.0) | 1.2–1.5 million nodes/s |
| Same, 2 threads | 1.7–1.9 million nodes/s |
| 2 threads against 1 (60 games) | 13 / 14 / 33, −6 ± 57 Elo: **no measurable gain** |
| Peak memory, 16 / 64 MB hash, 1 thread | 37 / 85 MB |
| Peak memory, 256 MB hash, 2 threads | 277 MB |

Thread scaling needs retesting on a machine with more real cores.

## Diagnostics

**Tactics:** 1.1 solved 59 of 60 at 1 s each on `tests/suites/tactics60.epd` (1.0: 58).
The positions come from 1.0's own games with Stockfish 16 at depth 14 as referee, so
this is not comparable with published suites.

**Endgames without tablebases:** 1.1 converted 10 of 10 random won positions in each of
K+Q, K+R, K+P, K+B+B and K+B+N against a lone king, at 0.2 s per move. These rely partly
on the lone-king rule, which changes evaluation only against a lone king and was not
tested by SPRT.

No positional test suite was run: none was available offline.

## Correctness checks

- Perft matches published counts (including the deep set).
- Legal moves match python-chess: 30,000 positions (move generator, Phase 1).
- 2,000 three-piece tablebase results match python-chess.
- Fixed-depth scores match a simple reference search with pruning off.
- Incremental and recomputed network states are identical; SIMD matches scalar.
- Unit tests pass under GCC, address/undefined-behaviour sanitizers (quick mode) and as
  a Windows program under Wine; a 4-thread search showed no races under ThreadSanitizer.
- Windows build: games through a UCI client, and the same bench node count as Linux.

**Not tested:** real Windows hardware, MSVC, ARM, AVX-512, or driving TITAN from Arena,
Cute Chess, Banksia or ChessBase in this environment.
