# BlockBrawl: a parallel voxel world engine (and the 1v1 game that runs on it)

**CS417 Parallel and Distributed Computing · Project 2 · Instructor: Waheed Ahmad**

| Member | Reg. no. |
|---|---|
| Muhammad Haris | 2023428 |
| Muhammad Bilal Shaikh | 2023802 |
| Raja Bilal Khurram | 2023591 |

The workload is the world engine of a voxel game: **light propagation** through a 3D block
grid (block light from torches, glowstone and lava, plus sky light) and **TNT chain-reaction
explosions**. Lighting is a multi-source, bucketed BFS over an implicit graph (irregular graph
traversal). The frontier changes size every level and light crosses every partition boundary.
We wrote one serial reference and two parallel designs, and compare them on the same worlds:

- **Design A, OpenMP:** one shared frontier per light level, all threads expand it, and every
  write to the light array is an atomic max (CAS). Level-synchronous, no redundant work.
- **Design B, POSIX threads:** the x-z plane is cut into column chunks, and each chunk is owned
  by one thread that alone reads and writes its cells (no atomics). Light crossing into another
  owner's chunk becomes a `(cell, value)` message. Bulk-synchronous rounds use a hand-built
  mutex + condition-variable barrier.

Explosions (ray marching, wave-by-wave chain reaction) have a serial and an OpenMP version.

The same C++ sources also compile to **WebAssembly** (emscripten, pthreads become Web Workers)
and run inside **BlockBrawl**, a free browser game: two players fight in a night-time arena over
WebRTC. Every torch placed or TNT exploded triggers a parallel relight, and the HUD shows its
timing, messages and rounds. Press `O` in game to colour the terrain by owner thread.

**Play it: https://blockbrawl.vercel.app** (create a match, send the invite link; or practice vs the bot).

Design notes: [docs/DESIGN.md](docs/DESIGN.md). Measured numbers: [results/tables.md](results/tables.md).
Figures: [figures/](figures/). Session log / next steps: [HANDOFF.md](HANDOFF.md).

## Layout

```
engine/include/vx/world.hpp     world storage, block table, terrain generator API
engine/include/vx/light.hpp     lighting API: serial, design A, design B, stats
engine/include/vx/explode.hpp   explosion API
engine/src/world.cpp            deterministic terrain generator (OpenMP over x)
engine/src/light_common.hpp     shared per-column seeding (identical in all versions)
engine/src/light_serial.cpp     serial reference: Dial's bucket queue
engine/src/light_omp.cpp        design A: OpenMP shared frontier + atomic max
engine/src/light_pthreads.cpp   design B: pthreads owned chunks + message rounds + barrier
engine/src/explode.cpp          explosions: serial + OpenMP
engine/tests/check.cpp          445 correctness checks (normal, PDCRemainder-737, boundary)
engine/bench/bench.cpp          timing driver (warm-up + median of 5, CSV out)
engine/bench/run_all.sh         every experiment in the report (E1-E7)
engine/bench/plot.py            CSV -> figures/*.png + results/tables.md
engine/wasm/api.cpp             C API exported to JavaScript
game/                           the browser game (Vite + three.js + PeerJS)
results/                        hardware.txt, correctness.txt, summary_*.csv, raw_*.csv, tables.md
```

## Build and run

Needs a C++20 compiler with OpenMP. On macOS Apple clang has no OpenMP: `brew install gcc`
(the Makefile uses `g++-15`; override with `make CXX=g++-14`). On Linux: `make CXX=g++`.

```bash
cd engine
make                 # build/check and build/bench
make test            # correctness tests -> results/correctness.txt
make bench           # all experiments (~25 s) -> results/*.csv
uv run --no-project --with matplotlib python bench/plot.py   # figures + results/tables.md
```

One configuration by hand:

```bash
./build/bench --worlds=512x128x512 --impls=serial,omp,pt --threads=2,4,8 \
              --chunks=16 --assigns=cyclic,slab --reps=5
./build/bench --worlds=256x96x256 --blast=12 --threads=2,4,8      # explosions
./build/bench --stream=512 --threads=2,4,8,10                       # bandwidth ceiling
```

The game (needs Node 18+ and, to rebuild the engine, emscripten: `brew install emscripten`):

```bash
cd engine && make wasm            # -> game/public/engine/engine.{mjs,wasm} (+ single-thread fallback)
cd ../game && npm install && npm run dev      # http://localhost:5173
npm run build                                 # static site in game/dist
```

Deployed at https://blockbrawl.vercel.app (Vercel project `blockbrawl`, linked from `game/`;
redeploy with `cd game && vercel --prod`). `game/vercel.json` sends the COOP/COEP headers that WebAssembly threads need.

## How the brief's requirements are covered

| Requirement | Where |
|---|---|
| C/C++ with OpenMP and/or pthreads | `light_omp.cpp` (OpenMP), `light_pthreads.cpp` (pthreads), `explode.cpp` (OpenMP) |
| Workload with a design decision, beyond the textbook examples | irregular multi-source BFS (lighting) + chain-reaction ray casting, `docs/DESIGN.md` |
| Serial reference + parallel version | `light_serial.cpp` vs A and B; `explode_serial` vs `explode_omp` |
| Serial reference itself verified | brute-force fixed-point solver in `tests/check.cpp` |
| Normal, uneven partition (**PDCRemainder-737**) and boundary tests | `tests/check.cpp`, output `results/correctness.txt` (445/445 pass) |
| Exact results for integer tests | all outputs are integers (light 0..15, block ids): byte-for-byte equality |
| 2 input sizes x 3 worker configs, serial and each case >= 3 runs | E1: 256x128x256 and 512x256x512 x 1,2,4,8,10 threads; 1 warm-up + 5 runs each |
| Speedup = median serial / median parallel | `bench.cpp`, `results/summary_*.csv` |
| Include communication | design B messages and bytes (`messages`, `comm_bytes` columns); browser run includes Web Worker hand-off |
| Compare two design choices | A vs B (E1, E4); slab vs cyclic and chunk size (E2, E5); static vs dynamic (E3) |
| Explain one bottleneck | memory bandwidth: E7 shows the ~3x read-bandwidth ceiling that caps lighting; E6 explosions (compute-bound) reach 5.5x |
| Measurement resolves an uncertain choice | E2 chunk-size x assignment sweep, E5 clustering on/off |
| Hardware details | `results/hardware.txt` |
| Each member's contribution, credits | `report/report.pdf` (Member Contributions, Credits), section below |

## Credits

- Lighting model (light levels 0-15 that drop by one per block, separate sky and block light) follows
  the well-known voxel-game convention. All code, textures and art here are our own: textures are drawn
  procedurally at start-up, and no game assets are used.
- Dial's algorithm (bucket-based shortest paths) and delta-stepping (Meyer and Sanders, 2003), which design A is an instance of (delta = 1).
- Libraries: [three.js](https://threejs.org) (MIT), [PeerJS](https://peerjs.com) (MIT) and its free
  public signalling server, [Vite](https://vitejs.dev) (MIT), Press Start 2P font via @fontsource (OFL),
  [emscripten](https://emscripten.org).
- Benchmark/report conventions reused from our Project 1 (OpenMP matrix multiplication).
