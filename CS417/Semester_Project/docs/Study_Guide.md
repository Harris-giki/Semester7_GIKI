# CS417 Semester Project: Study & Presentation Guide

**Parallel Dense Matrix Multiplication with OpenMP**

Muhammad Haris (2023428) · Muhammad Bilal Shaikh (2023802) · Raja Bilal Khurram (2023591)

> Read this top to bottom once. Part A explains every idea from zero. Part B explains *our*
> project. Part C is how to present it and the questions you are likely to be asked.
> Every number here comes from our own runs in `results/`.

---

## The project in 60 seconds (memorise this)

> We multiply two big square matrices, which is a classic heavy workload. We wrote a normal
> **serial** version and a **parallel** version using **OpenMP** on an Apple M4 laptop
> (4 fast cores + 6 slow cores). We tried **two ways to split the work** between threads:
> by **rows** of the answer, or by **square tiles** of the answer. We also tried **two ways to
> hand out the work**: **static** (decide in advance) and **dynamic** (hand out on demand).
> We checked with **265 tests** that the parallel answer is always the same as the serial
> answer, including an uneven case called **PDCRemainder-737**. Our best version, **tiles of
> 128 x 128 with dynamic scheduling**, is **4.5x faster** than serial at size 2048 and **3.9x**
> at size 4096 on 10 threads. Splitting by rows stops scaling at the big size because it
> keeps re-reading memory: that is our **bottleneck, memory bandwidth**.

---

# PART A: The concepts, from zero

## A1. Matrix multiplication

Two `n x n` grids of numbers, A and B. The answer C is another `n x n` grid. Each box of C is:

> **C[i][j] = (row i of A) "dot" (column j of B)**
> = A[i][0]·B[0][j] + A[i][1]·B[1][j] + … + A[i][n-1]·B[n-1][j]

Example with 2 x 2:

```
A = | 1 2 |   B = | 5 6 |   C[0][0] = 1·5 + 2·7 = 19
    | 3 4 |       | 7 8 |   C[0][1] = 1·6 + 2·8 = 22   ... and so on
```

**Why it is heavy:** each C box needs `n` multiplies and `n` adds, and there are `n²` boxes,
so the total work is **2n³ operations**. Doubling n makes it **8x more work**.
At n = 4096 that is **137 billion** operations. That's why it's worth parallelising.

**Why it is easy to parallelise:** every box of C can be computed **independently**. No box
needs another box's answer. So different threads can compute different boxes at the same
time without waiting for each other.

## A2. Serial vs parallel, threads and cores

- **Serial** = one worker does everything, step by step.
- **Parallel** = split the work so several workers do parts **at the same time**.
- A **core** is a physical worker inside the CPU. A **thread** is a stream of instructions
  that the OS puts on a core.
- Our laptop, the **Apple M4**, has **10 cores**: **4 performance (P) cores** (fast) and
  **6 efficiency (E) cores** (slow, power-saving). This "mixed" design matters a lot in our
  results.
- **Shared memory**: all threads see the same RAM, so they can all read A and B directly. No
  copying or message passing is needed (unlike MPI).

## A3. OpenMP: the tool we used

OpenMP lets you parallelise C/C++ loops by adding one line (a **pragma**) above the loop.
The compiler does the thread work for you.

```cpp
#pragma omp parallel for num_threads(4)
for (int i = 0; i < n; ++i) { ... }   // the n iterations get split among 4 threads
```

| OpenMP piece | What it means in plain words |
|---|---|
| `#pragma omp parallel` | "start a team of threads here" |
| `#pragma omp for` | "split this loop's iterations among the team" |
| `parallel for` | both of the above in one line |
| `num_threads(t)` | "use exactly t threads" |
| `collapse(2)` | "treat these two nested loops as one big loop", so there is more work to split |
| `schedule(static)` | divide iterations into **equal blocks in advance** (thread 0 gets the first block, and so on) |
| `schedule(dynamic)` | threads **grab the next piece when they finish** one (like a queue at a counter) |
| `schedule(runtime)` | "I'll choose static or dynamic later, while the program runs"; we set it with `omp_set_schedule()` |
| implicit **barrier** | at the end of a `parallel for`, every thread waits until all are done |
| `omp_get_wtime()` | a stopwatch, used for timing |

**Static vs dynamic analogy:** 10 students marking 100 papers.
*Static*: each gets 10 papers up front. If some students are slow, the fast ones finish early
and sit idle. *Dynamic*: papers sit in a pile and everyone takes the next one when free; fast
students mark more. Dynamic balances better but has a small cost: everyone walks to the
pile each time.

## A4. Data races (and why we have none)

A **data race** happens when two threads write the same memory location at the same time,
which gives garbage results. You normally fix it with locks or atomics, which are slow.

**Our design avoids it completely:** each box of C is owned by **exactly one** thread. A and B
are only **read**, and reading by many threads at once is safe. So we need **no locks, no
`critical`, no atomics**. The only waiting point is the barrier at the end of the loop.

## A5. Memory, caches and why loop order matters

The CPU is much faster than RAM. To hide this, it keeps recently used data in small fast
memories called **caches**:

| Level | Size (M4) | Speed |
|---|---|---|
| L1 cache | ~64 KiB per core | fastest |
| L2 cache | 16 MiB (shared by P-cores), 4 MiB (E-cores) | fast |
| RAM | 16 GB | slow (~120 GB/s total bandwidth) |

Data moves in chunks called **cache lines** (128 bytes on M4, that is 32 floats). When you read
one number, its neighbours come along for free.

**Row-major storage:** C/C++ stores a matrix row by row: `M[i][j]` is at position `i*n + j`.
So moving **along a row** reads neighbours (fast); moving **down a column** jumps `n`
numbers each step (slow, a new cache line every time).

**That is why loop order matters:**

- **i-j-k (naive)**: the innermost loop walks **down a column of B**, which is slow.
- **i-k-j (our serial)**: the innermost loop walks **along a row of B and a row of C**, which is fast.

Same maths, same answer, but on one thread i-k-j is **17x faster** at n = 2048
(0.60 s vs 10.39 s).

## A6. Cache blocking (tiling)

If a thread works on a **small square block (tile) of C**, it only needs a thin **strip** of A
and a thin **strip** of B. Those strips stay in cache and get **reused many times** before they
are thrown out. That cuts the trips to slow RAM a lot. This is the key idea behind fast
matrix libraries (BLAS).

## A7. Vectorisation (SIMD)

Modern CPUs can do the same operation on **several numbers in one instruction** (on M4: 4
floats at once with NEON). The compiler does this automatically for simple loops like
`c_row[j] += a * b_row[j]`, **if** it can prove the arrays don't overlap. If it can't, it adds
an extra check every time the loop starts. This is called **aliasing**, and it was a real bug
in our first version (see B6).

## A8. Measuring speed properly

- **Speedup** = serial time / parallel time. "4x" means 4 times faster.
- **Efficiency** = speedup / threads. 4x on 10 threads = 40% (each thread is 40% "useful").
- **Ideal** speedup = number of threads (almost never reached).
- **Median**: run each test several times, sort the times, take the middle one. It ignores a
  freak slow run (an "outlier"), unlike the average. **The brief requires median.**
- **Warm-up run**: the first run is slower (memory being set up, threads being created), so
  we run once untimed and then time the next runs.
- **GFLOP/s** = billions of floating-point operations per second = 2n³ / time.
- **Superlinear speedup** = more than ideal (for example 3.4x on 2 threads). It usually means
  something besides threads helped, such as better cache use.

## A9. Two more terms you'll hear

- **Memory bandwidth**: how many bytes per second RAM can deliver (M4: ~120 GB/s for the
  whole chip). If your program needs more than that, adding cores doesn't help: it is
  **memory-bound**.
- **False sharing**: two threads write **different** numbers that sit in the **same cache
  line**. The line keeps bouncing between cores even though there is no real conflict, and
  everything slows down.

---

# PART B: Our project, step by step

## B1. What is in the folder

```
include/matmul.hpp     the "menu": function names and options
include/inputs.hpp     makes the test matrices + the rule for "same answer"
src/sequential.cpp     naive (i-j-k) and serial (i-k-j) versions
src/openmp.cpp         the parallel versions: rows and tiled
tests/check.cpp        265 correctness checks
bench/bench.cpp        the stopwatch program (runs, medians, CSV files)
bench/run_all.sh       runs all experiments E1-E6
bench/plot.py          turns results into charts and tables
results/               all our measured data
figures/               the 4 charts
report/report.pdf      the IEEE-format paper
Makefile               "make", "make test", "make bench", "make report"
```

## B2. The four versions

| Version | Idea | Role |
|---|---|---|
| **naive** (i-j-k) | textbook loop, reads B down columns | only to show loop order matters |
| **serial** (i-k-j) | cache-friendly loop | **the reference answer and the baseline for speedup** |
| **rows** (OpenMP) | each thread computes **whole rows** of C | design choice 1a |
| **tiled** (OpenMP) | each thread computes **128 x 128 tiles** of C | design choice 1b |

**Why the baseline is i-k-j and not naive:** if we compared against the slow naive loop, we
could claim an "82x speedup", but most of that would come from the better loop order, not
from threads. That would be misleading. We compare like with like. *(The project we started
from made exactly this mistake and reported 72.9x.)*

## B3. How the work is split (draw this on the board!)

*(See the colour diagram in Study_Guide.pdf: rows give each thread whole rows of C; tiles give each thread square blocks.)*

**Rows:** thread 0 gets rows 0-1, thread 1 gets rows 2-3, and so on. Simple. But to compute
**one row of C**, a thread must read **all of B**.

**Tiles:** C is cut into squares. To compute one tile, a thread needs only **one strip of A**
(its rows) and **one strip of B** (its columns), and it reuses them for the whole tile.

Code for rows (the core idea in 3 lines):

```cpp
#pragma omp parallel for schedule(runtime) num_threads(threads)
for (int i = 0; i < n; ++i)            // each thread gets some rows i
    for (k...) for (j...) C[i][j] += A[i][k] * B[k][j];
```

Code for tiles:

```cpp
#pragma omp parallel num_threads(threads)
{
    std::vector<float> buffer(T*T);          // each thread's private scratch tile
    #pragma omp for collapse(2) schedule(runtime)
    for (tile_row...) for (tile_col...) {    // all tiles form one big task list
        zero the buffer;
        for each k-strip: buffer += A-strip x B-strip;
        copy buffer into its place in C;     // "assembly"
    }
}                                            // barrier: C is complete
```

## B4. Who owns what (very likely viva question)

| Data | Who can touch it | Protection needed? |
|---|---|---|
| A, B | all threads, **read only** | none |
| C | split into rows/tiles, **one owner each** | none (no two threads write the same box) |
| private buffer (tiled) | one per thread, 64 KiB | none (private) |
| loop counters | private to each thread | none |

**Dependencies:** C[i][j] needs row i of A and column j of B, but never another box of C. The
only "chain" is the running sum over k inside one box, and we keep that inside one thread. If
we split k between threads, two threads would add into the same box (a race), and we'd need
a reduction.

**Edges:** if n doesn't divide evenly by the tile size, the last tile is just smaller:
`size = min(T, n - start)`.

**Assembly of the final result:** no separate "gather" step. Rows write straight into C.
Tiles are built in the private buffer, then copied into place. The barrier at the end
guarantees C is complete.

## B5. How we proved it's correct

- **Integer tests:** fill A and B with whole numbers from -4 to 4. Every intermediate sum is a
  whole number below 16.7 million (2²⁴), so float maths is **exact**, and the parallel answer
  must match **bit for bit**.
- **Decimal (float) tests:** random numbers in [-1, 1]. Allowed difference:
  `|parallel - serial| <= 0.001 + 0.001·|serial|`. (In practice ours matched exactly, because
  every version adds in the same order and we told the compiler not to fuse multiply+add:
  `-ffp-contract=off`.)
- **Sentinel trick:** before each parallel run, fill C with 12345. If a thread forgets a box, it
  stays 12345, and the test fails.
- **Three groups of tests (what the brief asks):**
    - **Normal:** n = 256, 512, including an identity test (B = I, so C must equal A).
    - **PDCRemainder-737 (uneven partition):** n = 737 = 11 x 67, which doesn't divide evenly by
    anything we use. With 4 threads the rows split 184/184/184/185; with 10 threads, 73 or 74
      each. 32-wide tiles leave a last tile only **1 column** wide; 128-wide tiles give only
      **36 tiles** with a 97-wide edge.
    - **Boundary:** a 1x1 matrix, more threads than rows (n = 2 with 10 threads), tile bigger than
      the matrix, n = 63/64/65 around the tile size, and bad input (n = 0, null pointer) must be
      rejected.
- **Total: 265 checks, all pass.**
- **Do the tests actually catch bugs?** We broke the edge code on purpose and **160 of 265
  checks failed**, exactly the tiled ones. So yes.

## B6. The story of the bug we fixed (a good thing to tell)

1. Our first tiled version was **slower than rows**, and with 2 threads even slower than serial.
2. We asked the compiler for its vectorisation report (`-fopt-info-vec`). It said the loop was
   vectorised **but** it had to add an **overlap check** before every short inner loop,
   because it couldn't prove C and B don't overlap (aliasing).
3. Fix: each thread adds into its own **private buffer** marked `__restrict` ("this doesn't
   overlap anything"), then copies the finished tile into C.
4. Result at n = 2048, 10 threads: **0.197 s → 0.140 s** (same tile size), and **0.114 s** with
   128-tiles. Tiled went from worst to best.

Lesson: **measure, find out why, fix**. Don't assume.

## B7. How we measured

| Rule | What we did |
|---|---|
| Inputs | random floats, fixed seed 2026, so the same matrices every time |
| Warm-up | 1 untimed run first |
| Repeats | **5 timed runs** each (7 for n = 737), serial too. The brief asks for at least 3 |
| Result | **median** of the runs |
| Speedup | median serial / median parallel |
| Cooling | 30 s pause between experiments; the laptop is fanless and slows when hot |
| Check | every configuration's output compared with serial |

**The experiments:**

| ID | What | Why |
|---|---|---|
| E4 | tile size 16 → 512 (run first) | to pick the best tile size: **128** |
| E1 | **main**: n = 2048 & 4096 × 2, 4, 10 threads × rows/tiled × static/dynamic | the brief's "2 sizes × 3 configurations" + design comparison |
| E2 | **PDCRemainder-737** timing | uneven partition performance |
| E3 | threads 1 → 10 at n = 2048 | scaling curve, P-core vs E-core effect |
| E5 | naive vs serial, 1 thread | shows the loop-order trap |
| E6 | 1 thread at n = 737 | explains the "superlinear" result |

## B8. The results (with what each one means)

**Main table (speedup vs serial):**

| | n=2048 2 thr | 4 thr | 10 thr | n=4096 2 thr | 4 thr | 10 thr |
|---|---:|---:|---:|---:|---:|---:|
| rows static | 1.59 | 2.60 | 4.14 | 1.52 | 1.72 | 2.32 |
| rows dynamic | 1.55 | 2.49 | 3.72 | 1.36 | 1.91 | 2.53 |
| tiled static | 1.34 | 2.84 | 4.29 | 1.61 | 2.76 | **4.01** |
| tiled dynamic | **1.77** | **3.05** | **4.54** | **1.79** | **2.90** | 3.91 |

Serial times: **0.575 s** (n = 2048) and **5.165 s** (n = 4096).

![Fig 1](../figures/fig1_speedup_main.png)

### Story 1: Rows vs tiles, and the bottleneck (memory bandwidth)

- At **n = 2048** they're close (4.54x vs 4.14x). B is 16 MiB, the same as the P-core L2
  cache, so B mostly stays in cache.
- At **n = 4096** rows collapse (2.3-2.5x) while tiles hold (~4x). B is now 64 MiB, which no
  longer fits. **Every row re-reads all 64 MiB of B from RAM.**
- Do the maths: 4096 rows × 64 MiB = **~275 GB** read. In 2.04 s that's **~135 GB/s**, but the
  M4 can only deliver **~120 GB/s**. Rows are asking for more than the memory can give:
  **memory-bound**. Adding cores doesn't help (4 → 10 threads: 1.72x → 2.32x only).
- Tiles read only **~4.3 GB** (64x less), because each strip is reused 128 times. So tiles are
  limited by compute, not memory, and keep scaling (2.76x → 4.01x).

**One-liner:** *"Rows re-read B for every row; once B doesn't fit in cache, the RAM can't keep
up. Tiles reuse small pieces of B from cache, so they don't hit that wall."*

### Story 2: Static vs dynamic depends on the work

- **Rows prefer static.** All rows are equal work, so there is nothing to balance. Dynamic
  just adds the "walk to the pile" cost for every row. At n = 737 it's worse still, because a
  row is 2948 bytes (not a multiple of the 128-byte cache line), so neighbouring rows given to
  different threads share a cache line: **false sharing**. Numbers: 4.14x static vs 3.72x
  dynamic (2048), 4.86x vs 3.71x (737).
- **Tiles prefer dynamic**, especially when there are few tiles. At n = 737 there are only 36
  tiles for 10 threads. Static gives 4 tiles to six threads and 3 to four, **no matter if a
  thread is on a fast or slow core**, so fast cores wait for slow ones. Dynamic lets fast
  cores take more: **7.96x vs 6.55x**. With many tiles (1024 at n = 4096) they tie (3.91x vs
  4.01x, within noise).

### Story 3: Why it doesn't scale past 4 threads (the E-cores)

![Fig 2](../figures/fig2_thread_scaling.png)

- Threads 1-4 run on the **fast P-cores**; threads 5-10 also use the **slow E-cores**.
- Tiled dynamic: 4 threads = 2.91x, 10 threads = 4.17x. So the **six E-cores together add
  only ~1.3x**, about a fifth of a serial run each.
- Even 4 P-cores give 2.9x, not 4x: the serial run uses one core at its **highest clock
  speed**, while 4 busy cores share one L2 cache and (we believe) run at a lower clock. We
  can't measure the clock from normal software, so say "we believe".

### Story 4: The tile-size trade-off (runtime vs memory vs coordination)

![Fig 3](../figures/fig3_tile_size.png)

| Tile T | number of tiles (n=2048) | buffer per thread | speedup 2048 | speedup 4096 |
|---:|---:|---:|---:|---:|
| 16 | 16,384 | 1 KiB | 2.46x | 2.25x |
| 64 | 1,024 | 16 KiB | 3.84x | 3.71x |
| **128** | **256** | **64 KiB** | **4.75x** | **4.01x** |
| 512 | 16 | 1 MiB | 3.57x | 2.84x |

- **Too small:** lots of tiles (good balancing), but very short loops (overhead) and little
  reuse of B.
- **Too big:** the buffer stops fitting in L1 (64 KiB), and too few tiles: 16 tiles for 10
  threads means 4 threads sit idle in the second round.
- **128 is the sweet spot:** the buffer equals the L1 size, and there are still 25+ tiles per
  thread.

### Story 5: The "superlinear" 737 result

- At n = 737, tiles with 2 threads gave **3.40x** (more than 2!), and 10 threads gave **7.96x**.
- Is that cheating? We tested it (**E6**): tiled on **1 thread** is already **1.93x faster** than
  serial (16.5 ms vs 31.8 ms), because of better cache use, not threads.
- The real thread speedup is 16.5 / 4.0 ≈ **4.1x**, the same as at n = 2048. Mystery solved by
  a measurement.

### Story 6: Noise, outliers and heat

- Only **2 outliers out of 527 timed runs** (one slow run each, probably another app). The
  median ignores them.
- Heat: in an early run without pauses, serial time crept from **0.573 s to 0.700 s (+22%)** as
  the laptop warmed up. With 30 s pauses it stayed within **5%**. That's why every experiment
  measures its own serial baseline.
- **One thing we can't explain** (be honest if asked): tiled + static + 2 threads is oddly slow
  (1.34x). Our guess: macOS sometimes puts one of the two threads on a slow E-core, and macOS
  doesn't let OpenMP pin threads to specific cores, so we couldn't test it.

![Fig 4](../figures/fig4_PDCRemainder-737.png)

---

# PART C: Presenting it

## C1. How the brief's "Complex Computing Problem" points map to our work

| Brief item | What to say | Where |
|---|---|---|
| 1. Conflicting requirements | tile size: speed vs memory (buffer) vs coordination (task count); private buffer = memory for speed; exact results vs FMA speed | Story 4 |
| 2. Depth of analysis | two ways to distribute (rows vs tiles) and two ways to coordinate (static vs dynamic) | Stories 1-2 |
| 3. Depth of knowledge | who owns which data, dependencies, OpenMP operations used | B4, A3 |
| 8. Interdependence | how we split C decides memory traffic, how C is assembled, and which schedule works | B4 + Stories 1-2 |
| 9. Requirement identification | tests/measurements settled doubts: is tiling worth it (bug story), which tile size (E4), is 737 real (E6) | B6, Stories 4-5 |

Also required by the brief: serial + parallel ✓, normal/uneven/boundary tests ✓,
**PDCRemainder-737 label** ✓, exact integer tests + stated float tolerance ✓, 2 sizes × 3 thread
counts ✓, ≥3 runs and median ✓, compare 2 design choices ✓, 1 bottleneck ✓, hardware ✓,
contributions ✓, credit reused material ✓.

## C2. Suggested 10-minute presentation split

| Who | Minutes | Covers |
|---|---|---|
| **Muhammad Bilal Shaikh** | 0-3 | problem + why it's heavy (2n³), serial versions, loop-order trap (17x), correctness tests & PDCRemainder-737 |
| **Muhammad Haris** | 3-6 | OpenMP design: rows vs tiles (draw the diagram), data ownership, static vs dynamic, the aliasing bug story |
| **Raja Bilal Khurram** | 6-10 | how we measured, main results table, bottleneck (bandwidth maths), E-core scaling, tile size, 737 superlinear, conclusion |

**Slide outline (12 slides):** 1 Title → 2 Problem & 2n³ → 3 Serial versions & loop order →
4 Partition diagram (rows vs tiles) → 5 Data ownership & OpenMP ops → 6 Correctness &
PDCRemainder-737 → 7 Setup & method → 8 Main results (Fig. 1) → 9 Bottleneck (bandwidth maths) →
10 Static vs dynamic + E-cores (Fig. 2) → 11 Tile trade-off (Fig. 3) → 12 Conclusion.

## C3. Live demo (if asked to run it)

```bash
cd ~/Desktop/2023802_2023428_2023591
make                      # compiles everything
make test | tail -3       # shows "265 checks, 0 failures"
./build/bench --sizes=2048 --threads=1,4,10 --reps=3 --strategies=rows,tiled \
   --schedules=dynamic --tiles=128 --raw=/tmp/r.csv --summary=/tmp/s.csv
```

The last command takes about 15 seconds and prints each configuration's median time and speedup.
Expect roughly 4-4.5x for tiled on 10 threads. Close other apps first.

## C4. Likely viva questions, with short answers

1. **Why matrix multiplication?** Heavy (2n³ work), every output independent (easy to split),
   but speed depends on memory access, so *how* you split it is a real design decision.
2. **Why OpenMP and not MPI/CUDA?** Shared-memory laptop CPU; OpenMP is the natural fit. No
   NVIDIA GPU on the Mac, so no CUDA.
3. **What is a race condition, and how did you avoid it?** Two threads writing the same place.
   Each box of C has one owner thread; A and B are read-only, so we need no locks.
4. **Why not split the k loop too?** Then two threads would add into the same C box (a race), and
   we'd need a reduction. There's already plenty of parallelism in i and j.
5. **What does `collapse(2)` do?** Merges the tile-row and tile-column loops into one list of
   tiles, so there are more pieces to share (256 instead of 16 at n = 2048).
6. **Static vs dynamic, which is better?** Depends: equal work (rows) → static; few or uneven
   pieces on mixed cores (tiles) → dynamic.
7. **What is PDCRemainder-737?** Our uneven-partition test: n = 737 = 11 × 67, which never divides
   evenly by our thread counts or tile sizes, so the last rows/tiles are leftovers. It passes, and we
   also timed it.
8. **How do you know the answer is right?** 265 checks: exact integer tests, float tolerance
   0.001 + 0.001·|ref|, sentinel fill, and a deliberate-bug test (160 failures caught).
9. **Why median, not average?** One slow freak run would pull the average; the median ignores it.
   The brief also requires median.
10. **Why is your baseline i-k-j?** Fair comparison: the naive loop is 17x slower, so using it
    would fake an "82x speedup".
11. **Why isn't speedup 10x on 10 threads?** 6 of the 10 cores are slow E-cores; P-cores clock
    lower when all busy; rows are also limited by memory bandwidth.
12. **What's your bottleneck?** Memory bandwidth for rows at n = 4096: it needs ~135 GB/s, the M4
    gives ~120 GB/s. Tiles need 64x less traffic.
13. **Why tile size 128?** Measured (E4): best at both sizes. 128 × 128 × 4 bytes = 64 KiB = L1
    size, and still enough tiles to balance.
14. **How can speedup be 3.4x on 2 threads?** Tiling itself makes it 1.93x faster even on one thread
    (E6). The thread part is normal (~4.1x on 10).
15. **What's the private buffer for?** It lets the compiler drop its overlap checks
    (`__restrict`), so the inner loop runs fast. It costs 64 KiB per thread plus a copy.
16. **What is false sharing?** Two threads writing different data in the same 128-byte cache line;
    the line ping-pongs between cores. Hurts rows + dynamic at n = 737.
17. **What communication cost is there in shared memory?** No messages, but thread start-up, the
    barrier, dynamic's task hand-out, and memory traffic. All of it is inside our timing.
18. **What was hardest?** The tiled version was slower at first; the compiler's vectorisation
    report showed the aliasing checks; the private buffer fixed it.
19. **What would you improve?** Pack B into contiguous tiles, hand-written SIMD kernels, compare
    against a BLAS library, pin threads to cores (on Linux).
20. **Is any of this reused?** Yes, we started from a public repo (credited as ref. [1]) and
    reused the rows/tiles idea. We dropped CUDA, rewrote the rest and measured everything
    ourselves.

## C5. Numbers cheat-sheet

| Fact | Number |
|---|---|
| Machine | Apple M4: 4 P-cores + 6 E-cores, 16 GB, ~120 GB/s |
| Work | 2n³ → 17.2 GFLOP at 2048, 137 GFLOP at 4096 |
| Serial time | 0.575 s (2048), 5.165 s (4096), 31.8 ms (737) |
| Best speedup 2048 | 4.54x (tiled, dynamic, 10 thr), 0.127 s |
| Best speedup 4096 | 4.01x (tiled static) / 3.91x (tiled dynamic) |
| Rows at 4096 | only 2.32-2.53x (memory-bound) |
| PDCRemainder-737 best | 7.96x (of which 1.93x from tiling alone) |
| Naive vs i-k-j | 11.8x slower (1024), 17.3x slower (2048) |
| Best tile | 128 (64 KiB buffer) |
| Tests | 265 checks, 0 failures; deliberate bug → 160 failures |
| Repeats | 1 warm-up + 5 timed (7 at 737), median |
| Outliers | 2 out of 527 runs |
| Aliasing fix | 0.197 s → 0.140 s (n = 2048, 10 threads) |
