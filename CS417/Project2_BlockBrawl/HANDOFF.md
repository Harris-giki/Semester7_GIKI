# HANDOFF: read this first in a new Claude session

This file is the running log for CS417 Project 2 ("BlockBrawl"). If you are a new
Claude session picking this up, read this file and `docs/DESIGN.md`, then continue
from **Next steps**. Update the log and push after every milestone.

- Repo: `Harris-giki/Semester7_GIKI`, folder `CS417/Project2_BlockBrawl/`
- Branch: `cs417/project2-voxel-arena`
- Project 1 (OpenMP matmul) is not in this repo; it lives on the user's Desktop
  (`~/Desktop/2023802_2023428_2023591`). We follow its conventions: g++-15 + OpenMP
  on macOS, median of 5 timed runs after 1 warm-up, IEEE report, same three members:
  Muhammad Haris (2023428), Muhammad Bilal Shaikh (2023802), Raja Bilal Khurram (2023591).
- Machine: Apple M4 (4 P-cores + 6 E-cores, 10 logical), 16 GB, macOS 26.
- Toolchain: `g++-15` (Homebrew GCC 15) for native; `emcc` (Homebrew emscripten) for WebAssembly.

## The assignment, in one paragraph

C/C++ with OpenMP/pthreads/MPI/CUDA. A serial reference + parallel version, compared on
normal inputs, an uneven partition (label it **PDCRemainder-737** in the report) and a
boundary case (exact compare for integers). Two input sizes x three worker configs, serial
and each parallel case at least 3 runs, speedup = median serial / median parallel, include
communication. Compare two design choices on the same workload, explain one bottleneck,
explain a runtime/memory/coordination tradeoff, data ownership, dependencies, API calls,
and use a measurement to resolve an uncertain design choice. Submit one ZIP: code, build
and run commands, tests, timings, short report, hardware, each member's contribution, credits.

## The idea

A two-player voxel PvP arena game in the browser (original blocky art, deployable for free on
Vercel, peer-to-peer over WebRTC), whose **world engine is the parallel project**: a C++
voxel engine that computes **light propagation** (block light from torches/glowstone/lava,
and sky light) as a multi-source bucketed BFS over a 3D grid (irregular graph traversal),
plus **TNT chain-reaction explosions** (ray casting + wave-by-wave chain reaction).
The same C++ code is compiled natively (benchmarked for the report) and to WebAssembly with
pthreads (runs inside the game; the HUD shows live serial vs parallel relight timings).

## Status log

| Date | Milestone |
|---|---|
| 2026-12-21 | Branch + folder created, design written (docs/DESIGN.md) |

## Next steps

1. Engine: serial, OpenMP (design A), pthreads (design B) lighting; serial + OpenMP explosions.
2. tests/check.cpp: normal, PDCRemainder-737, boundary cases -> results/correctness.txt
3. bench/bench.cpp + run_all.sh + plot.py -> results/*.csv, figures/*.png
4. engine/wasm: emscripten build (pthreads) -> game/public/engine/
5. game/: Vite + three.js voxel arena, PeerJS lobby (room codes), PvP melee + TNT + torches.
6. vercel.json with COOP/COEP headers (needed for SharedArrayBuffer / wasm threads).
7. Report (IEEE, like project 1) + ZIP.
