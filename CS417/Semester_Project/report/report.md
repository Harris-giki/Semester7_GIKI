# Parallel Dense Matrix Multiplication with OpenMP

**CS417 Parallel and Distributed Computing · Semester project report**
**Instructor:** Waheed Ahmad

**Group:** Muhammad Haris (2023428) · Muhammad Bilal Shaikh (2023802) · Raja Bilal Khurram (2023591)

> **Note to the group (delete before submitting):** sections marked **✍️ TO WRITE** are the
> comparison and analysis parts. The brief asks that these be written by us, not by an LLM,
> so they are left as prompts. Everything else (design, tests, setup, measured tables and
> figures) is filled in from the code and from our own runs in `results/`. Re-read and edit
> those parts too so they're in our own words. Export to PDF/Word when done.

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
- **Edge handling:** the tile loop clamps every tile with `std::min(start + T, n)`, so `n`
  does not have to be a multiple of `T` or of the thread count (tested by PDCRemainder-737).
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

`tests/check.cpp` runs **207 checks**; full output is in `results/correctness.txt`
(**207 passed, 0 failed**).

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
(fewer for the large normal cases) and tile sizes `{32, 64}` where relevant.

| Group | Cases | Why |
|---|---|---|
| Normal | n = 256, 512 random; 512 integer; 512 identity (`B = I`, so `C` must equal `A`) | ordinary evenly-divisible sizes |
| **PDCRemainder-737** (uneven partition) | n = 737, random and integer, 1-10 threads, tiles 32 and 64 | 737 = 11 x 67, so it never divides evenly: 4 threads get 184/184/184/185 rows, 10 threads get 73 or 74; 64-wide tiles leave a 33-wide last tile, 32-wide tiles leave a **1-wide** last tile |
| Boundary | n = 1; n = 2 with 10 threads (more threads than rows); n = 3 with tile 1, 2, 64 (tile larger than matrix); n = 63, 64, 65 with tile 64 (one below, exactly, one above); invalid input (n = 0, null pointer, 0 threads, tile 0) must throw | edge cases |

As a check that the tests can actually catch bugs, we deliberately broke the edge-tile clamp
(`cols = min(T, n - c0 - 1)`): **108 of 207 checks failed**: every `tiled` configuration caught it, while the `rows` checks (which do not use that code) still passed.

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

## 5. Results

All numbers below are copied from `results/tables.md`, which `bench/plot.py` generates from the
raw CSVs. Every parallel result in every experiment matched the serial reference (`correct = yes`).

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

### Figures

![E1 speedup](../figures/fig1_speedup_main.png)

![E3 thread scaling](../figures/fig2_thread_scaling.png)

![E4 tile size](../figures/fig3_tile_size.png)

![E2 PDCRemainder-737](../figures/fig4_PDCRemainder-737.png)

## 6. ✍️ TO WRITE: Comparison and analysis

*Write each part in your own words, using the tables and figures above. Delete these prompts.*

**6.1 Serial vs parallel.** How does speedup change from 2 to 4 to 10 threads, and from
n = 2048 to n = 4096? Is it close to ideal? Point out any trend across sizes.

**6.2 Design choice 1: rows vs tiled (Depth of analysis).** Compare the two partitionings at
each size and thread count. Which wins where, by how much, and what about the memory access
pattern explains it?

**6.3 Design choice 2: static vs dynamic.** Compare the two schedules, especially at 10
threads (see E3 and the E-core region in the scaling figure) and at n = 737 (E2).

**6.4 Requirement identification.** Which design choice were we unsure about before measuring
(e.g. tile size, or whether tiling helps at all on this machine), which experiment settled it
(E4 / E1), and what did we pick?

**6.5 Conflicting requirements / trade-off.** Describe one trade-off between runtime, memory
and coordination cost, e.g. small tiles give more tasks for load balancing but more loop
overhead and less reuse; dynamic scheduling balances load but adds per-chunk coordination.

**6.6 Interdependence.** Connect how we partition C, how each thread computes its part, and
how the final C is assembled (section 2.1), and how a change in one affects the others.

**6.7 Outliers.** Point out any configurations with outliers (outliers column) or a large
min/max spread and give a likely cause.

**6.8 Loop order (E5).** How much faster is `i-k-j` than `i-j-k` with one thread, and why does
that matter for how speedup is reported?

## 7. ✍️ TO WRITE: Bottleneck

Explain one bottleneck in detail with evidence from the numbers (for example: why efficiency
drops once threads go past 4, or memory bandwidth / cache behaviour at n = 4096).

## 8. ✍️ TO WRITE: Conclusion

## 9. Member contributions

| Member | Contribution |
|---|---|
| Muhammad Haris (2023428) | ✍️ |
| Muhammad Bilal Shaikh (2023802) | ✍️ |
| Raja Bilal Khurram (2023591) | ✍️ |

## 10. Credits and reused material

- The starting point was the public repository
  [AliSharjeell/pdc-project](https://github.com/AliSharjeell/pdc-project) by Muhammad Saim,
  Ali Sharjeel and Mishaal Fahim (OpenMP vs CUDA matrix multiplication). We reused the idea
  of row and tile partitioning with `schedule(runtime)`. We dropped the CUDA part and rewrote
  the serial baseline, tests, benchmark driver, experiments and plots, and all measurements
  are our own.
- OpenMP API specification 5.2 (openmp.org) for the scheduling semantics.
- ✍️ add any other sources you used (lecture slides, articles, AI tools if your instructor
  requires them to be declared).

## Appendix: how to reproduce

```bash
make && make test
make bench
uv run --no-project --with matplotlib python bench/plot.py
```
