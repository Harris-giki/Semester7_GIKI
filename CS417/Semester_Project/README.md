# Parallel Dense Matrix Multiplication with OpenMP

**CS417 Parallel and Distributed Computing · Semester project · Instructor: Waheed Ahmad**

| Member | Reg. no. |
|---|---|
| Muhammad Haris | 2023428 |
| Muhammad Bilal Shaikh | 2023802 |
| Raja Bilal Khurram | 2023591 |

We multiply two dense `n x n` single-precision matrices (`C = A x B`, `2n³` floating-point operations) with a serial C++ reference and an OpenMP parallel version, check that both produce the same result, and measure how the parallel version scales on an Apple M4 (4 performance + 6 efficiency cores).

The parallel version has two design choices that we compare on the same workload:

1. **Partitioning:** `rows` (each thread owns whole rows of C) vs `tiled` (each thread owns T x T tiles of C, cache blocked).
2. **Scheduling:** `static` (equal blocks fixed up front) vs `dynamic` (threads take the next row/tile when they finish).

The write-up is an IEEE-format paper: [report/report.pdf](report/report.pdf) (LaTeX source: [report/report.tex](report/report.tex)). A plain-language study and presentation guide is in [docs/Study_Guide.pdf](docs/Study_Guide.pdf). Measured numbers are in [results/tables.md](results/tables.md), figures in [figures/](figures/).

## Layout

```
include/matmul.hpp     API: serial, naive and OpenMP versions, options
include/inputs.hpp     seeded input generator + comparison/tolerance rule
src/sequential.cpp     serial reference (i-k-j) and textbook naive (i-j-k)
src/openmp.cpp         OpenMP version: rows / tiled, static / dynamic
tests/check.cpp        correctness tests (normal, PDCRemainder-737, boundary)
bench/bench.cpp        timing driver (median of repeated runs, CSV output)
bench/run_all.sh       runs every experiment in the report
bench/plot.py          CSV -> figures/*.png and results/tables.md
results/               hardware.txt, correctness.txt, summary_*.csv, raw_*.csv, tables.md
figures/               plots used in the report
report/report.tex      IEEE-format report (IEEEtran), built to report/report.pdf
```

## Build and run

Requirements: a C++17 compiler with OpenMP. On macOS, Apple clang has no OpenMP, so install GCC with `brew install gcc` (the Makefile uses `g++-15`; override with `make CXX=g++-14` etc.). On Linux, `make CXX=g++`.

```bash
make                 # builds build/check and build/bench
make test            # correctness tests -> results/correctness.txt
make bench           # all timing experiments (~14 min) -> results/*.csv
uv run --no-project --with matplotlib python bench/plot.py   # figures + results/tables.md
make report          # IEEE report PDF (needs tectonic: brew install tectonic)
# (or: pip install matplotlib && python3 bench/plot.py)
```

Run a single configuration by hand:

```bash
./build/bench --sizes=2048 --threads=4 --reps=5 --strategies=tiled \
              --schedules=dynamic --tiles=64 --raw=/tmp/raw.csv --summary=/tmp/sum.csv
```

## How the brief's requirements are covered

| Requirement | Where |
|---|---|
| C/C++ with OpenMP | `src/openmp.cpp` |
| Serial reference + parallel version | `src/sequential.cpp`, `src/openmp.cpp` |
| Normal, uneven partition (**PDCRemainder-737**) and boundary tests | `tests/check.cpp`, output in `results/correctness.txt` |
| Exact integer tests / stated float tolerance | integer inputs compared bit-for-bit; floats use `abs err <= 1e-3 + 1e-3·abs(ref)` (`include/inputs.hpp`) |
| 265 correctness checks, all passing | `results/correctness.txt` |
| 2 input sizes x 3 worker configurations | E1: n = 2048, 4096 x 2, 4, 10 threads (tile 128, chosen by the E4 sweep) |
| Serial and each parallel case run at least 3 times, speedup = median / median | every case: 1 warm-up + 5 timed runs (7 for n = 737) |
| Compare two design choices on the same workload | rows vs tiled, static vs dynamic (E1-E4) |
| Explain one bottleneck | report Sec. VIII (comparisons in Sec. VII) |
| Hardware details | `results/hardware.txt`, report Table II |
| Each member's contribution | report, Member Contributions |
| Credit reused material | below and report Acknowledgment + ref. [1] |

## Credits

The starting point for this project was the public repository [AliSharjeell/pdc-project](https://github.com/AliSharjeell/pdc-project) (Muhammad Saim, Ali Sharjeel, Mishaal Fahim), a matrix multiplication project comparing OpenMP and CUDA. We kept its row and tile partitioning idea for the OpenMP kernels. We removed the CUDA part, rewrote the serial baseline, tests, benchmark driver and plotting, and re-measured everything on our own hardware.
