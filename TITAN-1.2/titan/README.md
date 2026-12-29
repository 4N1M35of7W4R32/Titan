# TITAN chess engine 1.2

A UCI chess engine written from scratch in C++20: bitboard move generation, principal
variation search, a small self-trained NNUE network, several search threads, MultiPV
and Syzygy tablebases.

**TITAN has not been shown to be stronger than Stockfish, and is not expected to be.**
Measured results are in [docs/REPORT.md](docs/REPORT.md).

## Install (Windows)

`bin/titan.exe` is a 64-bit build (needs a CPU with POPCNT; uses AVX2 if present).
Add it to your chess program as a **UCI** engine. The network is built in.

- **Arena:** Engines → Install New Engine.
- **Cute Chess:** Tools → Settings → Engines → +.
- **ChessBase / Fritz:** Create UCI Engine.

## Options

| Option | Default | Meaning |
|---|---|---|
| Hash | 16 | Transposition table size, MB |
| Threads | 1 | Search threads |
| MultiPV | 1 | Number of lines to show |
| SyzygyPath | empty | Tablebase folders (`;` separated on Windows, `:` elsewhere) |
| UseNNUE | true | false uses the simple hand-written evaluation |
| EvalFile | embedded | Load a different network |
| Move Overhead | 30 | Milliseconds kept in reserve per move |
| Ponder | false | Allow thinking on the opponent's time |

`go` supports clocks, `movetime`, `depth`, `nodes`, `mate`, `searchmoves`, `infinite`,
`ponder` and `perft`. Extra commands: `eval`, `d`. Chess960 is not supported.

## Build (Linux)

CMake 3.20+ and a C++20 compiler (tested: GCC 13, Clang).

```
cmake --preset release
cmake --build --preset release -j
ctest --test-dir build --output-on-failure
```

`debug` enables sanitizers (run `./build-debug/titan_tests --quick`); `profile` keeps
symbols. Options: `-DTITAN_POPCNT=ON`, `-DTITAN_PEXT=ON`, `-DTITAN_NATIVE=ON`.

Cross-compile for Windows with MinGW-w64:

```
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DTITAN_POPCNT=ON
cmake --build build-win -j
```

Visual Studio and ARM builds are untested. Without GCC or Clang on x86-64 the network
uses its scalar code.

## Training your own network

```
./build/titan datagen data.bin 9000 4000 1     # games, nodes per move, seed
pip install numpy scipy
python3 tools/train.py --out net/titan.nnue data.bin
cmake --preset release && cmake --build --preset release -j   # embeds the new network
scripts/sprt.sh new_engine old_engine          # keep it only if it passes
# The shipped network used about 15.8 million positions.
```

## Testing

| Script | Purpose |
|---|---|
| `scripts/sprt.sh` | Sequential test between two builds |
| `scripts/benchmark_stockfish.py` | Match against any Stockfish binary |
| `scripts/differential_test.py` | Legal moves against python-chess |
| `scripts/tablebase_test.py` | Tablebase results against python-chess |
| `scripts/gui_smoke_test.py` | Complete games through a UCI client |
| `scripts/test_suite.py` | EPD tactical suites |

Set `TITAN_TB_PATH` to a tablebase folder to enable the tablebase unit tests.

## Layout

`src/` engine, `tests/` unit and integration tests, `tools/` training, `net/` the
network and its training record, `third_party/fathom/` Syzygy probing (MIT, see its
LICENSE), `docs/` design and results.

## Licence

TITAN's own code contains no Stockfish code or network; its network is trained only on
TITAN's self-play. No licence has been chosen for TITAN yet. That is the owner's call.
