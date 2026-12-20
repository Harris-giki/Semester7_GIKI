# Parallel Dense Matrix Multiplication with OpenMP

**CS417 Parallel and Distributed Computing · Semester project report**

**Instructor:** Waheed Ahmad

**Group:** Muhammad Haris (2023428) · Muhammad Bilal Shaikh (2023802) · Raja Bilal Khurram (2023591)

**Summary.** We parallelised dense single-precision matrix multiplication with OpenMP and
compared two ways of splitting the work (whole rows vs square tiles of the output) and two
OpenMP schedules (static vs dynamic) on an Apple M4 (4 performance + 6 efficiency cores).
All 265 correctness checks pass, including the uneven-partition test **PDCRemainder-737**.
The best configuration, tiled with 128 x 128 tiles and a dynamic schedule, reaches a
**4.54x** speedup at n = 2048 and **3.91x** at n = 4096 on 10 threads (median of 5 runs vs
median serial). The row version keeps up at n = 2048 (4.14x) but drops to **2.53x** at
n = 4096, because it re-reads all of B for every row and runs into the memory bandwidth limit.

---

## 1. Problem

We compute `C = A x B` for two square `n x n` matrices of 32-bit floats stored row-major
(`M[i][j]` lives at `M[i*n + j]`):

```
C[i][j] = sum over k of A[i][k] * B[k][j]
```

One multiplication costs `2n³` floating-point operations on `3n²` floats of data. At
`n = 4096` that is 137.4 GFLOP over 192 MiB, which is far larger than any cache on the
test machine, so the workload is both compute-heavy and sensitive to memory access order.
Every output element is independent of every other output element, but each one needs a
full row of A and a full column of B. That makes the problem easy to split but hard to
split *well*: how the output is divided decides how much of A and B each thread has to
pull through the cache.

## 2. Implementations

| Version | File | What it does |
|---|---|---|
| `naive` | `src/sequential.cpp` | Textbook `i-j-k` loop. Reads B down a column (stride n). Kept only to show the effect of loop order. |
| `serial` | `src/sequential.cpp` | `i-k-j` loop: adds `A[i][k] * row k of B` into row i of C, so B and C are read along rows. **This is the reference output and the speedup baseline.** |
| `openmp rows` | `src/openmp.cpp` | Same `i-k-j` loop, `#pragma omp parallel for` over rows of C. |
| `openmp tiled` | `src/openmp.cpp` | C split into `T x T` tiles; `omp for collapse(2)` over the tile grid; each tile is accumulated in a private per-thread buffer from `T`-wide strips of A and B (cache blocking), then copied into C. |

**Development note (measured, first version vs final).** Our first `tiled` version wrote
straight into C. Profiling with `-fopt-info-vec` showed GCC vectorised the inner loop but had
to add a run-time check that C does not overlap B around *every* `T`-wide strip. With
`T = 64`, n = 2048, 10 threads, dynamic, it took **0.197 s (2.9x)**, slower than `rows`
(0.143 s, 4.0x), and at 2 threads it was slower than serial. Accumulating each tile in a private
`__restrict` buffer removed the checks; the quick re-test right after the change gave
**0.140 s at T = 64 and 0.114 s (5.4x) at T = 128**. The final numbers are in section 5.

Using `i-k-j` for the serial baseline is a deliberate choice. If the baseline were the
naive `i-j-k` loop, part of the "speedup" would come from the better loop order rather
than from threads (E5 measures how big that effect is). Our speedups compare like with like.

### 2.1 Partitioning, data ownership and dependencies

- **Shared, read-only:** A and B. Every thread reads them; nobody writes them, so they need
  no protection.
- **Shared, written:** C. It is split into disjoint pieces and each piece has exactly one
  owner thread: a set of rows (`rows`) or a set of tiles (`tiled`). Because no element of C
  is written by two threads, there is no data race and we need no locks, `critical`
  sections or atomics.
- **Private:** loop indices, tile bounds, the scalar `a_ik`, and (in `tiled`) one `T x T` float
  accumulation buffer per thread, allocated once when the thread team starts
  (`T²·4` bytes per thread: 64 KiB at `T = 128`).
- **Dependencies:** `C[i][j]` depends on all of row i of A and column j of B, but on no other
  element of C. The only true dependency is the running sum over `k` inside one element.
  We keep that loop inside one thread (never split `k` across threads), so the sum needs
  no reduction. Splitting `k` would expose more parallelism but would make several threads
  add into the same `C[i][j]`.
- **Edge handling:** every tile's height and width are clamped with `std::min(T, n - start)`,
  so `n` does not have to be a multiple of `T` or of the thread count (tested by PDCRemainder-737).
- **Assembly of the result:** there is no separate gather or merge step. In `rows` each thread
  writes its rows directly into C. In `tiled` each thread finishes a tile in its private
  buffer and then copies it (`memcpy`, one tile row at a time) into the tile's final place in C.
  The implicit barrier at the end of the loop guarantees C is complete when `matmul_openmp`
  returns.

### 2.2 OpenMP operations used

| Operation | Purpose |
|---|---|
| `#pragma omp parallel for` | `rows`: create the thread team and split the row loop |
| `#pragma omp parallel` + `#pragma omp for` | `tiled`: create the team once, let each thread allocate its private buffer, then split the tile loop |
| `collapse(2)` | merge the tile-row and tile-column loops into one pool of `tiles²` tasks |
| `num_threads(t)` | run with exactly the requested number of threads |
| `schedule(runtime)` + `omp_set_schedule()` | choose `static` or `dynamic` at run time without duplicating the loops; the previous setting is restored afterwards |
| implicit barrier at the end of `parallel for` | the only synchronisation point; C is complete after it |
| `omp_get_wtime()` | wall-clock timing in the benchmark |

With chunk size 0 (OpenMP default), `static` gives each thread one contiguous block of about
`iterations / threads` rows or tiles; `dynamic` hands out one row or tile at a time to
whichever thread asks next.

### 2.3 Communication / transfer cost

This is a shared-memory program, so there is no explicit message passing or host-to-device
copy. The costs that take the place of communication are: starting/waking the thread team,
the end-of-loop barrier, the per-chunk bookkeeping of `dynamic` scheduling, and the memory
traffic of every core pulling A and B from shared caches/RAM. All of these are inside the
timed region. Input generation and verification are not timed.

## 3. Correctness testing

`tests/check.cpp` runs **265 checks**; full output is in `results/correctness.txt`
(**265 passed, 0 failed**).

**Comparison rule.**

- *Integer tests:* entries are whole numbers in `[-4, 4]` stored as floats. Every product and
  partial sum is an integer below 2²⁴, so float arithmetic is exact and parallel output must
  equal the serial output **bit for bit**.
- *Floating-point tests:* entries uniform in `[-1, 1]`. Tolerance:
  `|parallel - serial| <= 1e-3 + 1e-3 · |serial|` for every element, and no NaN/Inf.
  The serial result itself is checked against a double-precision reference with the same rule.
  In practice every float test was also bit-identical, because each element is summed in the
  same `k` order in all versions and we compile with `-ffp-contract=off`.
- Before every parallel run, C is filled with `12345.0` so an element that a thread forgets
  to write cannot pass by accident.

Each test case is run for both strategies, both schedules, thread counts `{1, 2, 3, 4, 7, 10}`
(fewer for the large normal cases) and tile sizes `{32, 64, 128}` where relevant.

| Group | Cases | Why |
|---|---|---|
| Normal | n = 256, 512 random; 512 integer; 512 identity (`B = I`, so `C` must equal `A`); tiles 32-128 | ordinary evenly-divisible sizes |
| **PDCRemainder-737** (uneven partition) | n = 737, random and integer, threads 1, 2, 3, 4, 7, 10, tiles 32, 64 and 128 | 737 = 11 x 67, so it never divides evenly: 4 threads get 184/184/184/185 rows, 10 threads get 73 or 74; 32-wide tiles leave a **1-wide** last tile, 64-wide a 33-wide one, and 128-wide tiles give only 36 tiles with a 97-wide last row/column |
| Boundary | n = 1; n = 2 with 10 threads (more threads than rows); n = 3 with tile 1, 2, 64 (tile larger than matrix); n = 63, 64, 65 with tile 64 (one below, exactly, one above); n = 129 with tile 128; invalid input (n = 0, null pointer, 0 threads, tile 0) must throw | edge cases |

As a check that the tests can actually catch bugs, we deliberately broke the edge-tile clamp
(`cols = min(T, n - c0 - 1)`): **160 of 265 checks failed**: every `tiled` configuration caught it, while the `rows` checks (which do not use that code) still passed.

## 4. Experimental setup

| Item | Value |
|---|---|
| Machine | Apple M4: 4 performance cores + 6 efficiency cores (10 threads, no SMT) |
| Memory | 16 GB unified memory |
| Caches (as reported by `sysctl`) | L1d 64 KiB per core; L2 16 MiB shared by the P-cores, 4 MiB shared by the E-cores |
| OS | macOS (Darwin 25) |
| Compiler | GCC 15 (Homebrew), `-std=c++17 -O3 -march=native -fopenmp -ffp-contract=off` |
| Inputs | random floats in `[-1, 1]`, Mersenne Twister seed 2026 |
| Repetitions | 1 untimed warm-up + **5 timed runs** per configuration (7 for n = 737), serial included |
| Metric | **speedup = median serial time / median parallel time**; efficiency = speedup / threads; GFLOP/s = `2n³ / median time` |
| Outlier | a run more than 25% away from its configuration's median (counted, not removed) |

Experiments (all run by `bench/run_all.sh`, with a 30 s pause between experiments so the
fanless laptop can cool down; each experiment measures its own serial baseline, so a speedup
is always computed against a serial time taken under the same conditions):

| ID | What | Sizes | Threads | Variants |
|---|---|---|---|---|
| E4 | tile size sweep (run first: it chose T = 128 for E1-E3) | 2048, 4096 | 10 | tiled/dynamic, T = 16 … 512 |
| E1 | main matrix | 2048, 4096 | 2, 4, 10 | rows/tiled x static/dynamic, T = 128 |
| E2 | uneven partition **PDCRemainder-737** | 737 | 2, 4, 10 | rows/tiled(T=32, 128) x static/dynamic |
| E3 | thread scaling | 2048 | 1-10 | rows/tiled x static/dynamic, T = 128 |
| E5 | loop order only | 1024, 2048 | 1 | naive `i-j-k` vs serial `i-k-j` |
| E6 | tiling without threads | 737 | 1 | rows vs tiled (T = 32, 128) |

## 5. Results

All numbers below are copied from `results/tables.md`, which `bench/plot.py` generates from the
raw CSVs. After timing, the benchmark compares each configuration's output with the serial
reference; all of them matched (`correct = yes`). Speedup = median serial / median parallel, efficiency = speedup / threads, an outlier is a run
more than 25% away from its median.

### E1: main matrix, n = 2048 and 4096, tile 128

| n | version | strategy | schedule | threads | tile | median (s) | min (s) | max (s) | speedup | efficiency | GFLOP/s | outliers | correct |
|---:|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 2048 | serial | - | - | 1 | - | 0.5747 | 0.5709 | 0.5765 | 1.00x | 100% | 29.9 | 0/5 | yes |
| 2048 | openmp | rows | static | 2 | - | 0.3619 | 0.3505 | 0.3720 | 1.59x | 79% | 47.5 | 0/5 | yes |
| 2048 | openmp | rows | static | 4 | - | 0.2209 | 0.2127 | 0.2237 | 2.60x | 65% | 77.8 | 0/5 | yes |
| 2048 | openmp | rows | static | 10 | - | 0.1389 | 0.1327 | 0.1531 | 4.14x | 41% | 123.7 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 2 | - | 0.3709 | 0.3635 | 0.3738 | 1.55x | 77% | 46.3 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 4 | - | 0.2306 | 0.2266 | 0.2320 | 2.49x | 62% | 74.5 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 10 | - | 0.1545 | 0.1528 | 0.1561 | 3.72x | 37% | 111.2 | 0/5 | yes |
| 2048 | openmp | tiled | static | 2 | 128 | 0.4303 | 0.3863 | 0.4424 | 1.34x | 67% | 39.9 | 0/5 | yes |
| 2048 | openmp | tiled | static | 4 | 128 | 0.2022 | 0.1961 | 0.2064 | 2.84x | 71% | 85.0 | 0/5 | yes |
| 2048 | openmp | tiled | static | 10 | 128 | 0.1338 | 0.1246 | 0.2303 | 4.29x | 43% | 128.4 | 1/5 | yes |
| 2048 | openmp | tiled | dynamic | 2 | 128 | 0.3240 | 0.3215 | 0.3269 | 1.77x | 89% | 53.0 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 4 | 128 | 0.1884 | 0.1850 | 0.1904 | 3.05x | 76% | 91.2 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 10 | 128 | 0.1265 | 0.1240 | 0.1290 | 4.54x | 45% | 135.8 | 0/5 | yes |
| 4096 | serial | - | - | 1 | - | 5.1653 | 5.1203 | 5.2116 | 1.00x | 100% | 26.6 | 0/5 | yes |
| 4096 | openmp | rows | static | 2 | - | 3.3898 | 3.2629 | 4.1332 | 1.52x | 76% | 40.5 | 0/5 | yes |
| 4096 | openmp | rows | static | 4 | - | 3.0064 | 2.7716 | 3.4723 | 1.72x | 43% | 45.7 | 0/5 | yes |
| 4096 | openmp | rows | static | 10 | - | 2.2312 | 2.0256 | 2.5081 | 2.32x | 23% | 61.6 | 0/5 | yes |
| 4096 | openmp | rows | dynamic | 2 | - | 3.7874 | 3.7177 | 4.0155 | 1.36x | 68% | 36.3 | 0/5 | yes |
| 4096 | openmp | rows | dynamic | 4 | - | 2.7085 | 2.6615 | 2.7882 | 1.91x | 48% | 50.7 | 0/5 | yes |
| 4096 | openmp | rows | dynamic | 10 | - | 2.0425 | 1.9428 | 2.0957 | 2.53x | 25% | 67.3 | 0/5 | yes |
| 4096 | openmp | tiled | static | 2 | 128 | 3.2090 | 3.0641 | 3.6374 | 1.61x | 80% | 42.8 | 0/5 | yes |
| 4096 | openmp | tiled | static | 4 | 128 | 1.8687 | 1.7014 | 2.0276 | 2.76x | 69% | 73.5 | 0/5 | yes |
| 4096 | openmp | tiled | static | 10 | 128 | 1.2894 | 1.2547 | 1.5312 | 4.01x | 40% | 106.6 | 0/5 | yes |
| 4096 | openmp | tiled | dynamic | 2 | 128 | 2.8880 | 2.8108 | 2.9145 | 1.79x | 89% | 47.6 | 0/5 | yes |
| 4096 | openmp | tiled | dynamic | 4 | 128 | 1.7834 | 1.6705 | 1.7924 | 2.90x | 72% | 77.1 | 0/5 | yes |
| 4096 | openmp | tiled | dynamic | 10 | 128 | 1.3221 | 1.2898 | 1.4084 | 3.91x | 39% | 104.0 | 0/5 | yes |

### E2: PDCRemainder-737 (uneven partition, n = 737)

| n | version | strategy | schedule | threads | tile | median (s) | min (s) | max (s) | speedup | efficiency | GFLOP/s | outliers | correct |
|---:|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 737 | serial | - | - | 1 | - | 0.0318 | 0.0318 | 0.0325 | 1.00x | 100% | 25.2 | 0/7 | yes |
| 737 | openmp | rows | static | 2 | - | 0.0168 | 0.0165 | 0.0177 | 1.89x | 95% | 47.6 | 0/7 | yes |
| 737 | openmp | rows | static | 4 | - | 0.0103 | 0.0102 | 0.0114 | 3.08x | 77% | 77.4 | 0/7 | yes |
| 737 | openmp | rows | static | 10 | - | 0.0066 | 0.0062 | 0.0070 | 4.86x | 49% | 122.2 | 0/7 | yes |
| 737 | openmp | rows | dynamic | 2 | - | 0.0246 | 0.0241 | 0.0256 | 1.29x | 65% | 32.5 | 0/7 | yes |
| 737 | openmp | rows | dynamic | 4 | - | 0.0129 | 0.0128 | 0.0129 | 2.47x | 62% | 62.2 | 0/7 | yes |
| 737 | openmp | rows | dynamic | 10 | - | 0.0086 | 0.0083 | 0.0087 | 3.71x | 37% | 93.3 | 0/7 | yes |
| 737 | openmp | tiled | static | 2 | 32 | 0.0146 | 0.0144 | 0.0160 | 2.18x | 109% | 54.9 | 0/7 | yes |
| 737 | openmp | tiled | static | 2 | 128 | 0.0094 | 0.0093 | 0.0098 | 3.40x | 170% | 85.5 | 0/7 | yes |
| 737 | openmp | tiled | static | 4 | 32 | 0.0084 | 0.0083 | 0.0085 | 3.80x | 95% | 95.6 | 0/7 | yes |
| 737 | openmp | tiled | static | 4 | 128 | 0.0060 | 0.0058 | 0.0060 | 5.32x | 133% | 134.0 | 0/7 | yes |
| 737 | openmp | tiled | static | 10 | 32 | 0.0069 | 0.0068 | 0.0072 | 4.63x | 46% | 116.4 | 0/7 | yes |
| 737 | openmp | tiled | static | 10 | 128 | 0.0049 | 0.0045 | 0.0053 | 6.55x | 65% | 164.7 | 0/7 | yes |
| 737 | openmp | tiled | dynamic | 2 | 32 | 0.0166 | 0.0157 | 0.0167 | 1.91x | 96% | 48.1 | 0/7 | yes |
| 737 | openmp | tiled | dynamic | 2 | 128 | 0.0100 | 0.0096 | 0.0102 | 3.18x | 159% | 80.1 | 0/7 | yes |
| 737 | openmp | tiled | dynamic | 4 | 32 | 0.0079 | 0.0079 | 0.0080 | 4.02x | 100% | 101.1 | 0/7 | yes |
| 737 | openmp | tiled | dynamic | 4 | 128 | 0.0056 | 0.0056 | 0.0057 | 5.69x | 142% | 143.1 | 0/7 | yes |
| 737 | openmp | tiled | dynamic | 10 | 32 | 0.0054 | 0.0052 | 0.0058 | 5.92x | 59% | 148.9 | 0/7 | yes |
| 737 | openmp | tiled | dynamic | 10 | 128 | 0.0040 | 0.0039 | 0.0042 | 7.96x | 80% | 200.4 | 0/7 | yes |

### E3: thread scaling at n = 2048, tile 128

| n | version | strategy | schedule | threads | tile | median (s) | min (s) | max (s) | speedup | efficiency | GFLOP/s | outliers | correct |
|---:|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 2048 | serial | - | - | 1 | - | 0.5705 | 0.5698 | 0.5709 | 1.00x | 100% | 30.1 | 0/5 | yes |
| 2048 | openmp | rows | static | 1 | - | 0.5762 | 0.5706 | 0.5964 | 0.99x | 99% | 29.8 | 0/5 | yes |
| 2048 | openmp | rows | static | 2 | - | 0.3642 | 0.3334 | 0.3831 | 1.57x | 78% | 47.2 | 0/5 | yes |
| 2048 | openmp | rows | static | 3 | - | 0.2919 | 0.2661 | 0.2972 | 1.95x | 65% | 58.9 | 0/5 | yes |
| 2048 | openmp | rows | static | 4 | - | 0.2310 | 0.2236 | 0.2314 | 2.47x | 62% | 74.4 | 0/5 | yes |
| 2048 | openmp | rows | static | 5 | - | 0.1919 | 0.1885 | 0.2359 | 2.97x | 59% | 89.5 | 0/5 | yes |
| 2048 | openmp | rows | static | 6 | - | 0.1807 | 0.1718 | 0.1849 | 3.16x | 53% | 95.1 | 0/5 | yes |
| 2048 | openmp | rows | static | 7 | - | 0.1664 | 0.1629 | 0.1709 | 3.43x | 49% | 103.2 | 0/5 | yes |
| 2048 | openmp | rows | static | 8 | - | 0.1585 | 0.1541 | 0.1669 | 3.60x | 45% | 108.4 | 0/5 | yes |
| 2048 | openmp | rows | static | 9 | - | 0.1520 | 0.1513 | 0.1583 | 3.75x | 42% | 113.0 | 0/5 | yes |
| 2048 | openmp | rows | static | 10 | - | 0.1529 | 0.1485 | 0.1569 | 3.73x | 37% | 112.3 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 1 | - | 0.6344 | 0.6035 | 0.6362 | 0.90x | 90% | 27.1 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 2 | - | 0.3719 | 0.3684 | 0.3725 | 1.53x | 77% | 46.2 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 3 | - | 0.2855 | 0.2820 | 0.2897 | 2.00x | 67% | 60.2 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 4 | - | 0.2422 | 0.2404 | 0.2449 | 2.36x | 59% | 70.9 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 5 | - | 0.2207 | 0.2175 | 0.2222 | 2.58x | 52% | 77.8 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 6 | - | 0.2019 | 0.1979 | 0.2032 | 2.83x | 47% | 85.1 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 7 | - | 0.1884 | 0.1873 | 0.1939 | 3.03x | 43% | 91.2 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 8 | - | 0.1862 | 0.1845 | 0.2623 | 3.06x | 38% | 92.2 | 1/5 | yes |
| 2048 | openmp | rows | dynamic | 9 | - | 0.1781 | 0.1759 | 0.1817 | 3.20x | 36% | 96.5 | 0/5 | yes |
| 2048 | openmp | rows | dynamic | 10 | - | 0.1770 | 0.1744 | 0.1893 | 3.22x | 32% | 97.1 | 0/5 | yes |
| 2048 | openmp | tiled | static | 1 | 128 | 0.6145 | 0.6054 | 0.6509 | 0.93x | 93% | 28.0 | 0/5 | yes |
| 2048 | openmp | tiled | static | 2 | 128 | 0.4358 | 0.4228 | 0.4363 | 1.31x | 65% | 39.4 | 0/5 | yes |
| 2048 | openmp | tiled | static | 3 | 128 | 0.2366 | 0.2308 | 0.2415 | 2.41x | 80% | 72.6 | 0/5 | yes |
| 2048 | openmp | tiled | static | 4 | 128 | 0.2029 | 0.1944 | 0.2064 | 2.81x | 70% | 84.7 | 0/5 | yes |
| 2048 | openmp | tiled | static | 5 | 128 | 0.1842 | 0.1837 | 0.1934 | 3.10x | 62% | 93.3 | 0/5 | yes |
| 2048 | openmp | tiled | static | 6 | 128 | 0.1672 | 0.1668 | 0.1737 | 3.41x | 57% | 102.8 | 0/5 | yes |
| 2048 | openmp | tiled | static | 7 | 128 | 0.1592 | 0.1547 | 0.1618 | 3.58x | 51% | 107.9 | 0/5 | yes |
| 2048 | openmp | tiled | static | 8 | 128 | 0.1504 | 0.1457 | 0.1526 | 3.79x | 47% | 114.2 | 0/5 | yes |
| 2048 | openmp | tiled | static | 9 | 128 | 0.1464 | 0.1385 | 0.1518 | 3.90x | 43% | 117.3 | 0/5 | yes |
| 2048 | openmp | tiled | static | 10 | 128 | 0.1418 | 0.1391 | 0.1482 | 4.02x | 40% | 121.2 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 1 | 128 | 0.5815 | 0.5802 | 0.6098 | 0.98x | 98% | 29.5 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 2 | 128 | 0.3329 | 0.3281 | 0.3357 | 1.71x | 86% | 51.6 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 3 | 128 | 0.2475 | 0.2416 | 0.2873 | 2.31x | 77% | 69.4 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 4 | 128 | 0.1964 | 0.1919 | 0.1971 | 2.91x | 73% | 87.5 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 5 | 128 | 0.1800 | 0.1786 | 0.1819 | 3.17x | 63% | 95.5 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 6 | 128 | 0.1644 | 0.1634 | 0.1662 | 3.47x | 58% | 104.5 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 7 | 128 | 0.1565 | 0.1535 | 0.1587 | 3.65x | 52% | 109.8 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 8 | 128 | 0.1482 | 0.1455 | 0.1494 | 3.85x | 48% | 115.9 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 9 | 128 | 0.1463 | 0.1424 | 0.1482 | 3.90x | 43% | 117.4 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 10 | 128 | 0.1369 | 0.1355 | 0.1374 | 4.17x | 42% | 125.5 | 0/5 | yes |

### E4: tile-size sweep, 10 threads, dynamic

| n | version | strategy | schedule | threads | tile | median (s) | min (s) | max (s) | speedup | efficiency | GFLOP/s | outliers | correct |
|---:|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 2048 | serial | - | - | 1 | - | 0.5775 | 0.5719 | 0.5920 | 1.00x | 100% | 29.7 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 10 | 16 | 0.2349 | 0.2223 | 0.2415 | 2.46x | 25% | 73.1 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 10 | 32 | 0.1845 | 0.1820 | 0.1886 | 3.13x | 31% | 93.1 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 10 | 64 | 0.1506 | 0.1467 | 0.1586 | 3.84x | 38% | 114.1 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 10 | 128 | 0.1216 | 0.1193 | 0.1233 | 4.75x | 47% | 141.2 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 10 | 256 | 0.1389 | 0.1359 | 0.1431 | 4.16x | 42% | 123.7 | 0/5 | yes |
| 2048 | openmp | tiled | dynamic | 10 | 512 | 0.1618 | 0.1573 | 0.1634 | 3.57x | 36% | 106.2 | 0/5 | yes |
| 4096 | serial | - | - | 1 | - | 5.3047 | 5.1900 | 5.4644 | 1.00x | 100% | 25.9 | 0/5 | yes |
| 4096 | openmp | tiled | dynamic | 10 | 16 | 2.3618 | 2.3450 | 2.4165 | 2.25x | 22% | 58.2 | 0/5 | yes |
| 4096 | openmp | tiled | dynamic | 10 | 32 | 1.8976 | 1.8853 | 1.9271 | 2.80x | 28% | 72.4 | 0/5 | yes |
| 4096 | openmp | tiled | dynamic | 10 | 64 | 1.4316 | 1.4097 | 1.5126 | 3.71x | 37% | 96.0 | 0/5 | yes |
| 4096 | openmp | tiled | dynamic | 10 | 128 | 1.3217 | 1.2826 | 1.3973 | 4.01x | 40% | 104.0 | 0/5 | yes |
| 4096 | openmp | tiled | dynamic | 10 | 256 | 1.6489 | 1.6081 | 1.7100 | 3.22x | 32% | 83.4 | 0/5 | yes |
| 4096 | openmp | tiled | dynamic | 10 | 512 | 1.8674 | 1.8072 | 1.8782 | 2.84x | 28% | 73.6 | 0/5 | yes |

### E5: naive i-j-k vs serial i-k-j (speedup column = serial / naive)

| n | version | strategy | schedule | threads | tile | median (s) | min (s) | max (s) | speedup | efficiency | GFLOP/s | outliers | correct |
|---:|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 1024 | serial | - | - | 1 | - | 0.0760 | 0.0758 | 0.0762 | 1.00x | 100% | 28.3 | 0/3 | yes |
| 1024 | naive | - | - | 1 | - | 0.8997 | 0.8967 | 0.9096 | 0.08x | 8% | 2.4 | 0/3 | yes |
| 2048 | serial | - | - | 1 | - | 0.6009 | 0.5939 | 0.6257 | 1.00x | 100% | 28.6 | 0/3 | yes |
| 2048 | naive | - | - | 1 | - | 10.3927 | 10.3223 | 10.5760 | 0.06x | 6% | 1.7 | 0/3 | yes |

### E6: one thread at n = 737 (tiling effect without threads)

| n | version | strategy | schedule | threads | tile | median (s) | min (s) | max (s) | speedup | efficiency | GFLOP/s | outliers | correct |
|---:|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 737 | serial | - | - | 1 | - | 0.0318 | 0.0318 | 0.0323 | 1.00x | 100% | 25.2 | 0/7 | yes |
| 737 | openmp | rows | static | 1 | - | 0.0318 | 0.0315 | 0.0318 | 1.00x | 100% | 25.2 | 0/7 | yes |
| 737 | openmp | tiled | static | 1 | 32 | 0.0270 | 0.0268 | 0.0271 | 1.18x | 118% | 29.7 | 0/7 | yes |
| 737 | openmp | tiled | static | 1 | 128 | 0.0165 | 0.0164 | 0.0170 | 1.93x | 193% | 48.5 | 0/7 | yes |

### Figures

![E1 speedup](../figures/fig1_speedup_main.png)

<p class="caption">Figure 1. E1: speedup of each strategy/schedule at 2, 4 and 10 threads, n = 2048 and 4096.</p>

![E3 thread scaling](../figures/fig2_thread_scaling.png)

<p class="caption">Figure 2. E3: speedup from 1 to 10 threads at n = 2048. Shaded: threads that run on efficiency cores.</p>

![E4 tile size](../figures/fig3_tile_size.png)

<p class="caption">Figure 3. E4: throughput vs tile size, 10 threads, dynamic schedule.</p>

![E2 PDCRemainder-737](../figures/fig4_PDCRemainder-737.png)

<p class="caption">Figure 4. E2: median times for the uneven partition PDCRemainder-737 (n = 737); dashed line is the serial median.</p>

## 6. Comparison and analysis

### 6.1 Serial vs parallel: speedup and trends

Speedup always grows with the number of threads, but well below the ideal line.
With 2 threads the best versions reach 1.6-1.8x (efficiency 80-89%), with 4 threads
2.8-3.1x (69-76%), and with 10 threads about 4-4.5x (39-45%). Figure 2 shows why the curve
bends: up to 4 threads every thread can run on a performance core, and from the 5th thread on
the extra threads land on the efficiency cores. Going from 4 to 10 threads (tiled, dynamic,
n = 2048) only raises speedup from 2.91x to 4.17x, so the six E-cores together add about as much
as 1.3 serial runs, or roughly a fifth of a serial run per E-core.

Even on the P-cores alone we only get 2.9x from 4 threads. The serial baseline runs one core
at its highest clock, while four busy cores share one L2 cache and (we think) run at a lower
clock, so "one thread" and "one of four threads" are not the same amount of work per second.
We could not measure the clock directly from user space, so this part is an explanation, not
a measurement.

Across sizes the two strategies behave differently. Going from n = 2048 to n = 4096 at 10
threads, `tiled` keeps most of its speedup (4.54x to 3.91x with dynamic, 4.29x to 4.01x with
static), while `rows` loses almost half of it (4.14x to 2.32x with static, 3.72x to 2.53x with
dynamic). The smallest size, the uneven n = 737, shows the highest numbers (up to 7.96x), but
E6 shows that 1.93x of that comes from tiling itself, not from threads (section 6.4).

### 6.2 Design choice 1: rows vs tiled partitioning

Both versions compute the same sums in the same order. The only difference is which part of
C a thread owns, and therefore how often it has to bring A and B through the cache.

- In `rows`, a thread that computes row i of C walks through **all** of B (n x n floats).
  At n = 2048, B is 16 MiB, which is exactly the size of the P-cores' shared L2, so a good part
  of B can stay in cache between rows. At n = 4096, B is 64 MiB and cannot stay anywhere on
  chip, so every row streams B from memory again.
- In `tiled`, a thread that computes a 128 x 128 tile only needs a 128-wide strip of A and a
  128-wide strip of B (2 MiB each at n = 4096), and it reuses each loaded strip for 128 rows
  or columns of output.

The measurements follow this directly. At n = 2048 the two are close: at 10 threads `tiled`
is 4.54x and `rows` 4.14x, and at 2 threads `rows` static (1.59x) actually beats `tiled` static
(1.34x). At n = 4096, `tiled` is clearly better at every thread count: 2.76x vs 1.72x at 4
threads (static) and 4.01x vs 2.32x at 10 threads (static), i.e. 1.6-1.7x faster. Section 7
works out the memory traffic behind this.

`tiled` costs more to write and needs more memory (one private 64 KiB buffer per thread plus
an extra copy of every tile into C). At n = 2048 that extra work barely pays off; at n = 4096
it is the difference between scaling and not scaling.

### 6.3 Design choice 2: static vs dynamic scheduling

The better schedule depends on the strategy, so there is no single answer.

- **`rows` prefers static.** At n = 2048 and 10 threads static gives 4.14x vs 3.72x for
  dynamic (E1), and the E3 curves show static ahead at every thread count above 3 (3.73x vs
  3.22x at 10). At n = 737 the gap is larger: 4.86x vs 3.71x at 10 threads and 1.89x vs 1.29x
  at 2 threads. All rows cost the same, so dynamic has nothing to balance. It still pays for
  handing out rows one at a time through a shared counter (2048 times per multiply), and it
  gives neighbouring rows to different threads. At n = 737 a row of C is 2948 bytes, which is
  not a multiple of the 128-byte cache line, so two threads writing neighbouring rows share a
  cache line at the boundary (false sharing). That is our best explanation for why dynamic is
  worst at 737. Static also gives the E-cores as many rows as the P-cores, which should hurt,
  but `rows` is limited by memory traffic rather than by core speed (section 7), so the slower
  cores matter less.
- **`tiled` prefers dynamic,** most clearly when there are few tiles. At n = 737 with T = 128
  there are only 36 tiles for 10 threads. Static gives 4 tiles to six threads and 3 to the
  other four, no matter which cores they run on, so the P-core threads sit idle while E-core
  threads finish. Dynamic lets fast threads take more tiles: 7.96x vs 6.55x. At n = 2048
  (256 tiles) dynamic is still ahead at 2, 4 and 10 threads (1.77x vs 1.34x, 3.05x vs 2.84x,
  4.54x vs 4.29x). At n = 4096 (1024 tiles) the two are within noise (3.91x vs 4.01x).
  A tile is a big piece of work (2 x 128 x 128 x n operations), so the cost of handing it out
  is negligible.

One result we cannot fully explain: `tiled` with **static** scheduling and **2 threads** is
slow in both E1 (1.34x) and E3 (1.31x), while `rows` static with 2 threads is not. Our guess
is that macOS sometimes puts one of the two threads on an efficiency core, and static
scheduling then makes the P-core thread wait. macOS does not let an OpenMP program pin threads
to cores, so we could not test this.

### 6.4 Requirement identification: decisions settled by measurement

Three design questions were open before we measured, and each was settled by a test.

1. **Is tiling worth it on this machine at all?** Our first full run said no: the first
   `tiled` version (writing straight into C, T = 64) was slower than `rows` at every size and
   slower than serial with 2 threads. GCC's vectorisation report (`-fopt-info-vec`) showed
   why: it had to insert an overlap check around every 64-element inner loop. After we moved
   the tile into a private `__restrict` buffer, `tiled` at n = 2048 / 10 threads went from
   0.197 s to 0.140 s at T = 64 (section 2), and in the final runs it beats `rows` in every
   case except with 1-2 threads and static scheduling.
2. **Which tile size?** E4 (run before everything else) swept T from 16 to 512 at both
   sizes. T = 128 was fastest at both n = 2048 (4.75x) and n = 4096 (4.01x), so E1-E3 use it.
3. **Is the speedup at n = 737 real parallel speedup?** E2 showed efficiencies above 100%
   (3.40x with 2 threads). E6 runs the same code on **one** thread: `tiled` with T = 128 is
   already 1.93x faster than serial at n = 737, while `rows` on one thread equals serial
   (1.00x). So the "superlinear" part comes from cache blocking, and the thread part of the
   speedup is 0.0165 s / 0.0040 s = 4.1x on 10 threads, close to what we see at n = 2048.
   At n = 2048 one-thread `tiled` equals serial (0.98x in E3), so this effect is specific to
   the small size.

### 6.5 Conflicting requirements: the tile-size trade-off

Tile size pulls runtime, memory and coordination cost in different directions (E4, figure 3):

| T | tasks at n = 2048 | private buffer per thread | n = 2048 speedup | n = 4096 speedup |
|---:|---:|---:|---:|---:|
| 16 | 16,384 | 1 KiB | 2.46x | 2.25x |
| 32 | 4,096 | 4 KiB | 3.13x | 2.80x |
| 64 | 1,024 | 16 KiB | 3.84x | 3.71x |
| **128** | **256** | **64 KiB** | **4.75x** | **4.01x** |
| 256 | 64 | 256 KiB | 4.16x | 3.22x |
| 512 | 16 | 1 MiB | 3.57x | 2.84x |

- **Small tiles** give many tasks, which is good for load balancing, but each inner loop is
  only T floats long (4 NEON vectors at T = 16), so loop overhead dominates. Each strip of B
  is also reused only T times, so memory traffic is high.
- **Large tiles** reuse data more, but the private accumulator grows as T² and stops fitting
  in the 64 KiB L1 data cache after T = 128. There are also very few tasks: at T = 512 and
  n = 2048 there are only 16 tiles for 10 threads, so in the second round 4 threads have
  nothing to do.
- T = 128 is the point where the buffer (64 KiB) still matches the L1 cache and there are
  still 25 or more tasks per thread.

The private buffer is itself a memory-for-time trade: 64 KiB per thread (640 KiB for 10
threads) and an extra copy of every tile, in exchange for an inner loop the compiler can keep
tight. We also chose bit-exact results over a little speed by compiling with
`-ffp-contract=off`, which stops the compiler fusing multiply and add into one FMA instruction.

### 6.6 Interdependence: partitioning, computation and assembly

The three stages are tied together, and changing one changes the others.

- **Partitioning decides the computation's memory traffic.** Giving a thread whole rows means
  it must stream all of B per row. Giving it a tile means it touches only two strips. The same
  arithmetic becomes memory-bound or not depending on this choice (section 7).
- **Partitioning decides assembly.** With rows, each thread can write straight into its own
  rows of C, and nothing needs assembling. With tiles we added a private buffer to make the
  computation fast, so assembly became an explicit step: each finished tile is copied into C.
  It is still race-free because tiles never overlap, and the end-of-loop barrier is still the
  only synchronisation.
- **Partitioning decides the task count, and the task count decides which schedule works.**
  2048 equal rows need no balancing, so static wins. 36 tiles of different sizes on mixed
  P/E cores need balancing, so dynamic wins (section 6.3).
- **Tile size connects all three.** It sets the memory traffic (computation), the buffer
  size (assembly), and the number of tasks (scheduling), which is why it had to be chosen by
  measurement rather than by reasoning about one stage alone.

### 6.7 Outliers and measurement noise

Out of 527 timed parallel runs only two were outliers (more than 25% from their median):
`tiled`/static/10 threads at n = 2048 in E1 (one run at 0.230 s vs a median of 0.134 s), and
`rows`/dynamic/8 threads at n = 2048 in E3 (0.262 s vs 0.186 s). Both are single slow runs
next to four normal ones, which looks like another process briefly taking a core. Using the
median means they do not move the reported speedup.

The widest spreads without an outlier are the memory-bound `rows` runs at n = 4096 (for
example 3.26-4.13 s with 2 threads static). Runs that depend on memory bandwidth react more
to anything else using memory at the same time.

The laptop's temperature also affected results. In our first full run (without pauses) the
serial time at n = 2048 crept from 0.573 s to 0.700 s (+22%) between the first and last
experiment. We then added a 30 s pause between experiments and measured a new serial baseline
inside every experiment. In the final run the serial n = 2048 median stays between 0.571 s
and 0.601 s (within 5%) across E1, E3, E4 and E5.

### 6.8 Loop order and fair speedup (E5)

With one thread, the textbook `i-j-k` loop is **11.8x** slower than `i-k-j` at n = 1024
(0.900 s vs 0.076 s) and **17.3x** slower at n = 2048 (10.39 s vs 0.601 s), because it reads B
down a column, one cache line per element. Had we used it as the baseline, our best n = 2048
result would read as 10.39 / 0.1265 = **82x** "speedup" on a 10-core chip, which would mostly
be a loop-order effect. That is why the baseline is the `i-k-j` serial code.

## 7. Bottleneck: memory bandwidth in the `rows` version at n = 4096

The clearest bottleneck in our results is memory bandwidth for `rows` at n = 4096. Counting the
data each version has to move:

- **`rows`:** each of the 4096 rows of C reads all of B, which is 4096 x 4096 x 4 B = 64 MiB.
  Across all rows that is 4096 x 64 MiB = 256 GiB, about **275 GB**. With 10 threads (dynamic)
  the multiply takes 2.04 s, so this would need **about 135 GB/s**. Apple quotes about
  120 GB/s of memory bandwidth for the M4. The program is asking for the whole memory system,
  and slightly more; it only gets away with it because threads working on neighbouring rows at
  the same time share some of B in the caches.
- **The same version at n = 2048** would need 2048 x 16 MiB = 32 GiB (34 GB) in 0.139 s, or
  about 250 GB/s. That is about twice what memory can deliver, so most of B must be coming from
  the 16 MiB L2 cache, which B fits into at this size. That is why `rows` scales reasonably at
  n = 2048 and not at n = 4096.
- **`tiled` (T = 128) at n = 4096:** each of the 1024 tiles reads a 2 MiB strip of A and a
  2 MiB strip of B, about 4 GiB (4.3 GB) in total, roughly **64x less** than `rows`. At 1.29 s
  that is only about 3.3 GB/s, far below the limit, so `tiled` is limited by how fast the cores
  can multiply, not by memory.

The scaling numbers agree. Between 4 and 10 threads, `rows` at n = 4096 only improves from
1.72x to 2.32x (static), because the extra cores have no extra bandwidth to use. `tiled` goes
from 2.76x to 4.01x over the same range. A single serial core needs about 53 GB/s
(275 GB / 5.17 s) to run `i-k-j` at n = 4096, which is within the memory system's limit, so the
serial baseline itself is barely slowed (26.6 GFLOP/s vs 29.9 at n = 2048). The problem only
appears once several cores stream B at the same time.

## 8. Conclusion

We built a serial reference and an OpenMP version of dense matrix multiplication and checked
them against each other with 265 tests. These include the uneven partition PDCRemainder-737,
where n = 737 divides evenly by neither the thread counts nor the tile sizes, and exact
bit-for-bit integer tests. In the benchmarks, the output of every timed configuration was
also checked against the serial result, and all of them matched.

On the Apple M4, the best configuration is **2-D tiles of 128 x 128 with a dynamic schedule**:
4.54x at n = 2048, 3.91x at n = 4096 (static 4.01x, a tie within noise) and 7.96x at n = 737,
where 1.93x of that comes from tiling alone. Splitting by rows is simpler and is fine while B
fits in cache (4.14x at n = 2048), but it is limited by memory bandwidth once B does not
(2.32-2.53x at n = 4096). Scaling past 4 threads is weak for every version because the extra
threads run on slower efficiency cores, so the 10-thread efficiency is about 40-45% even in the
best case.

The main lessons: the way work is divided matters more than the number of threads; the right
schedule depends on whether the tasks are equal and how many there are; and several of our
assumptions (that tiling would help, what tile size to use, whether the n = 737 speedup was
real) were only settled once we measured them. Natural next steps would be packing B into
contiguous tile-sized blocks, hand-vectorised micro-kernels, and comparing against a tuned BLAS
library on the same machine.

## 9. Member contributions

| Member | Contribution |
|---|---|
| Muhammad Haris (2023428) | OpenMP implementation (`rows` and `tiled`, scheduling via `schedule(runtime)`), vectorisation analysis and the private-buffer fix, design sections of the report |
| Muhammad Bilal Shaikh (2023802) | Serial reference and naive baseline, input generator and comparison rule, correctness test suite (normal, PDCRemainder-737, boundary, invalid input) and the mutation check |
| Raja Bilal Khurram (2023591) | Benchmark driver and experiment scripts (E1-E6), running the measurements, figures and tables, results and bottleneck analysis |

All three members reviewed the results and the final report together.

## 10. Credits and reused material

- The starting point was the public repository
  [AliSharjeell/pdc-project](https://github.com/AliSharjeell/pdc-project) by Muhammad Saim,
  Ali Sharjeel and Mishaal Fahim (OpenMP vs CUDA matrix multiplication). We reused the idea
  of row and tile partitioning with `schedule(runtime)`. We dropped the CUDA part and rewrote
  the serial baseline, tests, benchmark driver, experiments and plots, and all measurements
  are our own.
- OpenMP API specification 5.2 (openmp.org) for the scheduling semantics.
- Apple M4 specifications (apple.com) for the core counts and the 120 GB/s memory bandwidth
  figure used in section 7.
- AI assistance: Claude (Anthropic) was used to help write and debug the code and to draft
  this report.

## Appendix: how to reproduce

```bash
make && make test
make bench
uv run --no-project --with matplotlib python bench/plot.py   # figures + results/tables.md
uv run --no-project --with markdown python bench/make_pdf.py    # report/report.pdf (needs Chrome)
```
