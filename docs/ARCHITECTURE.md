# TITAN architecture proposal

## 0. What to expect

Beating the latest Stockfish is the research goal, not a likely outcome. Stockfish has
many years of work by many contributors and a very large distributed testing effort
behind it, and it is still improving. A small project should expect to lose to it
heavily for a long time. TITAN therefore uses a ladder of measurable targets:

| Gate | Target | Proof |
|---|---|---|
| G1 | Correct rules and protocol | perft, differential tests (**done**) |
| G2 | Each search feature is a real gain | SPRT against the previous TITAN |
| G3 | Own network beats hand-written evaluation | SPRT |
| G4 | Beat a ladder of weaker rated engines | matches with error bars |
| G5 | Measure the gap to Stockfish 19 | time-odds matches, shrinking the odds over time |
| G6 | Superiority over Stockfish 19 | SPRT at equal conditions |

No strength claim is made before the matching gate passes.

## 1. What was studied in Stockfish

Read from the source of the Stockfish 19 release (`sf_19`) and of the development head
`081a29c1` (25 December 2026). The two differ, notably in the network.

| Area | Observed design | TITAN's plan |
|---|---|---|
| Search | Iterative deepening, PVS, aspiration windows; razoring, futility, null move with verification, IIR, ProbCut, singular extensions, LMR | Same family, added one at a time, each kept only if it passes SPRT. Constants are tuned for TITAN, not copied |
| Move ordering | Staged picker: TT move, good captures, quiets, bad moves. Several history tables, including continuation, pawn and correction histories | Staged picker. Start with killers, countermove, butterfly and capture history; add the rest if they test well |
| Transposition table (dev head) | 8-byte entries, 3 per 32-byte cluster, partial keys packed together, generation-based replacement | 3-way clusters with depth and age replacement, lock-free |
| Quiescence | Captures and evasions with stand-pat and pruning | Same, with static exchange evaluation |
| Threads | Shared TT, independent searchers, best thread chosen by vote | Lazy SMP first. No work-splitting scheme unless it beats Lazy SMP |
| Time | Soft and hard limits, adjusted by score trend and best-move stability | Simple soft/hard limits first, then the adjustments by SPRT |
| NNUE (SF 19) | HalfKAv2_hm, full-threat and pawn-pair inputs; 1024-wide accumulator, small 32-32-1 layers, 8 output stacks | Start much smaller (below) |
| Sliding attacks (dev head) | Hyperbola quintessence with AVX2 | Magic bitboards, optional PEXT; portable and measurable |

## 2. Modules

```
uci ── engine ── search ── movepick ── movegen ── position ── bitboard
                   │  ├── tt
                   │  ├── history
                   │  ├── timeman
                   │  └── threads
                   ├── eval (handcrafted → NNUE)
                   └── tablebases (Syzygy probe)
tools/: datagen, training (Python), match runner, test suites
```

As built: `search` holds ordering, history, time control and threads in one file, with
`tt`, `nnue`, `tb` (Fathom), `eval` (handcrafted fallback), `datagen`, `uci`, `movegen`,
`position` and `bitboard` beside it.

## 3. Evaluation

1. Material and piece-square tables, only as a working baseline.
2. NNUE `(768 → 128)x2 → 1`, incrementally updated, int16 quantised, scalar plus AVX2 (AVX-512 and NEON still to do),
   kernels checked bit-for-bit against scalar.
3. Then, one measured step at a time: king buckets, wider accumulator, output buckets,
   threat inputs.

King safety, pawn structure and the other concepts in the brief are learned by the
network from data, not written as separate terms.

## 4. Training loop

Self-play at fixed nodes → filter positions → train in PyTorch on a GPU → quantise →
SPRT against the current network → keep or reject. Validation loss alone never
promotes a network. Every run records seed, data hash, code commit and settings.

GPUs are used for training only. Alpha-beta evaluates positions one at a time, where
CPU SIMD avoids the cost of sending each one to a GPU.

## 5. Endgames

Syzygy probing through an existing, permissively licensed library (licence checked
before adoption). Fortresses, zugzwang and conversion are handled by search, network
training and dedicated test positions. Null-move pruning needs zugzwang safeguards.

## 6. Testing against Stockfish

- Opponent: the official Stockfish 19 release binary, version and checksum recorded.
- Runner: fastchess or cutechess-cli, paired games with colours swapped from one
  opening book, same machine, same Threads and Hash, no pondering, no other load.
- Regression: SPRT on game pairs, for example H0 = 0 and H1 = +3 Elo, alpha = beta = 0.05.
- Report: W/D/L, pentanomial counts, Elo with 95% interval, depth, NPS, memory,
  time losses, plus tactical, positional and endgame suites (diagnostics only).

## 7. Licensing

Stockfish is GPLv3. TITAN's code is written independently and contains no Stockfish
code, tables or network. Keep it that way: copying any of it would put TITAN under
GPLv3. python-chess (GPLv3) is used only by optional test scripts and is not linked
into the engine. Record the origin and terms of every training dataset. No licence
has been chosen for TITAN yet; that is the owner's decision.

## 8. Roadmap status

| Phase | Content | Status |
|---|---|---|
| 1 | Board, movegen, validation, UCI | Done |
| 2 | Alpha-beta, ordering, iterative deepening, basic evaluation | Done |
| 3 | PVS, table, quiescence, pruning, time management | Done; each passed SPRT |
| 4 | NNUE and training | Done; four network generations in use so far, each passed SPRT |
| 5 | Threads, Syzygy, SIMD, endgames | Done except AVX-512 and NEON kernels; no dedicated fortress or zugzwang evaluation |
| 6 | Competition testing | Partial: Stockfish 16, not 19 (see REPORT.md) |
| 7 | Release | Windows and Linux builds, documentation, report |

Next steps, in order of expected value: further training generations with more data;
static exchange evaluation; continuation and capture history; singular extensions;
king-bucketed network inputs; AVX-512 and NEON kernels. Each through SPRT.
