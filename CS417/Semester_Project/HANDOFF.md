# HANDOFF: read this first in a new Claude session

This file is the running log for CS417 Project 2 ("BlockBrawl"). If you are a new
Claude session picking this up, read this file and `docs/DESIGN.md`, then continue
from **Next steps**. Update the log and push after every milestone.

- Repo: `Harris-giki/Semester7_GIKI`, folder `CS417/Semester_Project/` on `main` (it replaced the older OpenMP matrix-multiplication project there)
- Branch: `main` (the old `cs417/project2-voxel-arena` branch was merged and deleted)
- The older OpenMP matrix-multiplication project was removed from main; it is still in git history and on the user's Desktop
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
| 2026-12-21 | Engine done: serial / OpenMP (A) / pthreads (B) lighting + serial/OpenMP explosions. `make test`: 445/445 pass (results/correctness.txt) |
| 2026-12-21 | `make bench` (bench/run_all.sh, 24 s): results/summary_E*.csv, raw_E*.csv, bench_log.txt, hardware.txt |
| 2026-12-21 | Lobby fix (net.js/main.js): host drops half-open joins instead of reporting the room full; 12 s open timeout; guest retries with backoff; readable errors; invite link `?room=` auto-joins. No TURN server yet: networks that block peer-to-peer still cannot connect (needs a TURN account, e.g. Metered or Cloudflare). |
| 2026-12-21 | Deployed: https://blockbrawl.vercel.app (Vercel project blockbrawl, `cd game && vercel --prod`). Live check: COOP/COEP headers present, threaded engine loads, 2-tab match via invite link `?room=CODE` works |
| 2026-12-21 | plot.py -> figures/e1..e7 + results/tables.md |
| 2026-12-21 | `make wasm` (threaded + single-thread fallback) -> game/public/engine/. Game written and tested in browser: practice vs bot, 2-tab PeerJS multiplayer (edits, TNT chain, hits all sync; block+light hashes identical on both peers), Parallel Lab 2.59x at 8 Web Workers, verified byte-identical (results/browser_lab.txt) |

## Key measured findings (for the report)

- E1 lighting, 2 sizes (256x128x256 = 8.7M cells, 512x256x512 = 68M cells): serial 12.8 / 104 ms.
  Best speedup ~3.1x (A static T=8, B cyclic T=8). T=8,10 add E-cores; A gets *slower* past 4 threads
  on the small world (2.47x -> 1.91x), B keeps improving (2.76x).
- E7 bandwidth: read 32 -> 101 GB/s (1 -> 10 threads) = ~3.1x ceiling => lighting is memory-bound;
  that is THE bottleneck to explain (setup = memset + streaming scan; propagation = latency-bound
  random neighbour access, +-dX = 33 KB stride).
- E6 explosions (compute-bound ray marching): 5.35-5.53x at 10 threads (ceiling for 4P+6E ~ 6x).
- E2 (design question resolved by measurement): B cyclic beats slab at T=4 (2.37 vs 1.94x, slab
  imbalance 1.94 because light sources are clustered west); bigger chunks = fewer messages
  (C4 1.31M msgs -> C64 80K) and cyclic/C64 is best at T=8 (3.40x).
- E5: with uniform sources (lit=0) slab wins (3.32x vs 2.82x): imbalance, not messages, is what hurts slab.
- E3: A static beats dynamic (2.95 vs 2.54x at T=10): dynamic(512) destroys frontier locality.
- E4 PDCRemainder-737 (737x64x737, T=3,5,7,8): A 2.18-2.86x; B slab imbalance 1.81-1.89; B cyclic
  with 47x47 chunks cuts every boundary (1.15M messages).
- T=1 overheads: A 0.92-0.94x (atomics/CAS), B 0.82-0.85x (owner lookups + division).

## Next steps

1. DONE: engine, tests, bench, plots, wasm, game.
2. DONE: deployed to https://blockbrawl.vercel.app. Still worth testing from two different machines/networks
   (WebRTC with STUN only; strict NATs may need a TURN server).
3. Report (IEEE format like project 1: report/report.tex built with tectonic), using results/tables.md,
   figures/, results/browser_lab.txt, docs/DESIGN.md. Must include: hardware, PDCRemainder-737 label,
   bottleneck (bandwidth, E7 vs E6), tradeoff (A atomics + 28 barriers/no redundant work vs B no atomics +
   messages + redundant expansions), data ownership, API calls (omp for/single/barrier, __atomic CAS,
   pthread_create/join/mutex/cond), member contributions (ask the user), credits.
4. ZIP: engine/ (no build/), results/, figures/, docs/, report PDF, game/ (no node_modules/dist), README.

## Dev notes

- Browser-pane preview: the app's own launcher could not start Vite from ~/Downloads (macOS folder
  permission); run `node node_modules/vite/bin/vite.js . --port 5174` from game/ in a shell instead.
- In dev builds `window.__bb` exposes state + actions for scripted testing.
- Game controls: WASD, Space, Shift, LMB hit/break/prime TNT, RMB place, 1-6, M engine mode, [ ] threads,
  O owner overlay, N day/night, B Parallel Lab.
