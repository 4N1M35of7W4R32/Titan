# TITAN chess engine

TITAN is a UCI chess engine written from scratch in C++20, with a small self-trained
neural network (NNUE) for evaluation. It runs on Windows and Linux.

It was written with AI assistance: the code, network training and testing were done by
Anthropic's Claude at the direction of the project owner.

Current version: **1.3**

## Features

- Bitboard move generation
- Principal variation search with a transposition table and quiescence search
- Null-move pruning, late-move reductions, shallow-depth pruning
- Static exchange evaluation, capture and continuation history, singular extensions
- Razoring, history pruning, ProbCut and correction history
- NNUE evaluation with AVX2 support, built into the program
- Exact play with king, bishop and knight against a lone king
- A small opening book with an optional gambit setting
- Multiple search threads and MultiPV
- Syzygy endgame tablebases (through Fathom)

## Strength

Results of 100-game matches at 8 seconds + 0.08 seconds per move, 64 MB hash, book off:

| Opponent | Wins / Losses / Draws | TITAN 1.3 score |
|---|---|---|
| TITAN 1.2 | 51 / 11 / 38 | 70% |
| Stockfish 16, UCI_Elo 2800 | 51 / 26 / 23 | 63% |
| Stockfish 16, UCI_Elo 3000 | 28 / 43 / 29 | 43% |
| Stockfish 16, UCI_Elo 3190 | 17 / 63 / 20 | 27% |

This is roughly 2950 on Stockfish 16's limited-strength scale at this time control. It
is **not** a CCRL or FIDE rating. TITAN is far weaker than full-strength Stockfish.
See [docs/REPORT.md](docs/REPORT.md) for test conditions and history.

## Install on Windows

Use `bin/titan.exe`, a 64-bit build. It needs a CPU with POPCNT and uses AVX2 if present.
Add it to your chess program as a **UCI** engine. No separate network file is needed.

- **Cute Chess:** Tools → Settings → Engines → +
- **Arena:** Engines → Install New Engine
- **ChessBase / Fritz:** Create UCI Engine

## Options

| Option | Default | Meaning |
|---|---|---|
| Hash | 16 | Transposition table size in MB |
| Threads | 1 | Search threads |
| MultiPV | 1 | Number of lines to show |
| SyzygyPath | empty | Tablebase folders (`;` separated on Windows, `:` elsewhere) |
| UseNNUE | true | `false` uses the simple hand-written evaluation |
| EvalFile | embedded | Load a different network |
| Move Overhead | 30 | Milliseconds kept in reserve per move |
| Ponder | false | Allow thinking on the opponent's time |
| Clear Hash | | Empty the transposition table |
| OwnBook | false | Play the first moves from the built-in book |
| Gambits | false | With OwnBook on, choose gambit lines where possible |

`go` supports clocks, `movetime`, `depth`, `nodes`, `mate`, `searchmoves`, `infinite`,
`ponder` and `perft`. Extra commands are `eval` and `d`.

## Known limitations

- Chess960 is not supported.
- The opening book is small: a few dozen lines.
- With a very short clock, the bishop and knight table is built in the background first.
- The Windows build has been tested under Wine. Visual Studio and ARM builds are untested.

## Build on Linux

You need CMake 3.20 or newer and a C++20 compiler (tested with GCC 13 and Clang).

```
cmake --preset release
cmake --build --preset release -j
ctest --test-dir build --output-on-failure
```

The `debug` preset is for sanitizer builds (run `./build-debug/titan_tests --quick`), and
`profile` keeps symbols. Optional settings: `-DTITAN_POPCNT=ON`, `-DTITAN_PEXT=ON`,
`-DTITAN_NATIVE=ON`.

Cross-compile for Windows with MinGW-w64:

```
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DTITAN_POPCNT=ON
cmake --build build-win -j
```

## Train a network

```
./build/titan datagen data.bin 9000 4000 1     # games, nodes per move, seed
pip install numpy scipy
python3 tools/train.py --out net/titan.nnue data.bin
cmake --preset release && cmake --build --preset release -j   # embeds the new network
scripts/sprt.sh new_engine old_engine          # keep it only if it passes
```

The included network was trained on about 27.8 million positions from TITAN's own games.
The training data is not included.

## Testing tools

| Script | Purpose |
|---|---|
| `scripts/sprt.sh` | Sequential test between two builds |
| `scripts/benchmark_stockfish.py` | Match against a Stockfish program |
| `scripts/differential_test.py` | Compare legal moves with python-chess |
| `scripts/tablebase_test.py` | Compare tablebase results with python-chess |
| `scripts/gui_smoke_test.py` | Play complete games through a UCI client |
| `scripts/test_suite.py` | Run EPD tactical suites |
| `scripts/endgame_test.py` | Check that won endgames are converted |

Set `TITAN_TB_PATH` to a tablebase folder to enable the tablebase unit tests.

## Layout

| Folder | Contents |
|---|---|
| `src/` | Engine |
| `tests/` | Unit and integration tests |
| `tools/` | Network training |
| `net/` | Network and its training record |
| `third_party/fathom/` | Syzygy probing code |
| `docs/` | Design and results |

## Licence

TITAN is released under the MIT licence. See [LICENSE](LICENSE).

## Credits

TITAN contains no Stockfish code or networks. It builds on well-known chess programming
techniques. Syzygy probing uses Fathom, under the MIT licence in
[third_party/fathom/LICENSE](third_party/fathom/LICENSE).
