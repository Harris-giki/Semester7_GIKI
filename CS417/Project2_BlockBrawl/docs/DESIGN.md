# BlockBrawl engine: design

## 1. Workload

The world is a 3D grid of blocks, `sx x sy x sz` (x, height, z). Every cell has two 4-bit
light values (stored as one byte each):

- **block light** from emitters: torch 14, glowstone 15, lava 15;
- **sky light**: 15 in every cell that sees the sky straight up, spreading sideways and
  down into caves and under trees.

Light moves to the 6 face neighbours and loses `atten(b)` per step, where `b` is the block
it enters: air/glass/torch 1, leaves 2, water 3; opaque blocks (atten 0) take no light.
The answer is the unique fixed point

    L(v) = max( src(v),  max over neighbours n of  L(n) - atten(v) )   (transparent v)
    L(v) = src(v)                                                       (opaque v)

so every correct algorithm gives **bit-identical integer output** whatever order it
processes cells in. That is what lets us compare serial and parallel exactly.

This is irregular graph traversal: a multi-source shortest-path problem on an implicit
graph whose vertices are transparent cells, with tiny integer weights 1..3. The frontier
size changes from level to level and depends on the terrain, and light crosses any
partition boundary we draw (dependencies between parts of the world).

Pipeline per relight (both channels):

1. zero the light arrays (regular, bandwidth-bound);
2. sky column pass: per (x,z) column, walk down from the top while the block is clear,
   set 15, record `bottom[col]` (regular, data-parallel per column);
3. seeding: block-light emitters, and the sky cells on the "shell" of the sky region
   (bottom of a column, or next to a column whose sky stops higher) (regular);
4. propagation: bucketed BFS (irregular, the hard part).

Second kernel, **TNT explosions**: each explosion casts R rays (Fibonacci sphere) that lose
power through blocks; blocks a ray still has power for are destroyed; TNT that is hit
detonates in the next wave (chain reaction = level-synchronous BFS over the TNT graph).
Within a wave every ray reads the world as it was at the start of the wave, so the set of
destroyed blocks is order-independent and serial/parallel compare exactly.

## 2. Memory layout

`idx(x,y,z) = ((x+1)*pz + (z+1))*py + (y+1)` with a one-cell BEDROCK border (`px = sx+2`
etc.). Columns are contiguous (y fastest), so the sky column pass streams memory and an
x-slab of the world is one contiguous range. Neighbour offsets are `+-1` (y), `+-py` (z),
`+-py*pz` (x). The border is opaque, so the BFS never needs a bounds check.

## 3. Serial reference: Dial's bucket queue

16 buckets indexed by light level. Process levels 15 down to 2; a cell in bucket k whose
current value is no longer k is stale and skipped. Because every step loses at least 1,
when bucket k is processed every value >= k is final, so each cell is expanded at most once
(work-efficient: O(cells touched)).

## 4. Design A: OpenMP, shared frontier, level-synchronous (light_omp.cpp)

One parallel region per channel. For each level k = 15..2:

1. `single`: prefix-sum the per-thread bucket sizes for level k -> offsets;
2. each thread copies its own bucket k into the shared frontier array (parallel gather);
3. `omp for schedule(runtime)` over the frontier: relax 6 neighbours with an
   **atomic max** (relaxed load, then CAS loop on the byte); a successful raise pushes the
   neighbour into the *thread-local* bucket of its new level.

Shared data: the light array (any thread may write any cell -> atomics). Coordination:
2 barriers per level, 14 levels per channel. No redundant work (same as serial).

## 5. Design B: pthreads, owner-computes chunks, bulk-synchronous messages (light_pthreads.cpp)

The x-z plane is cut into `C x C` column chunks. Each chunk has one owner thread
(assignment: **slab** = contiguous runs of chunks, or **cyclic** = chunk id mod T).
Only the owner ever reads or writes the light of its cells -> **no atomics**.

Each thread runs the serial bucket algorithm on its own cells. When a relaxation crosses
into a cell owned by another thread, it appends a message `(cell, value)` to an outbox for
that owner. Rounds:

    local Dial 15..2  ->  publish outboxes into mail[src][dst]  ->  barrier
    -> apply incoming messages (raise + push)  ->  barrier  ->  stop if nobody sent anything

The algorithm is label-correcting: a message can raise a cell that was already expanded
in an earlier round, so some cells are expanded more than once (redundant work), in exchange
for no atomics and far fewer barriers. We count messages, rounds and redundant expansions.
`pthread_barrier_t` does not exist on macOS, so we implement a sense-reversing barrier with
`pthread_mutex_t` + `pthread_cond_t`.

## 6. Design questions the measurements answer

- A vs B on the same worlds (shared frontier + atomics vs owned chunks + messages).
- In B: chunk size (8/16/32/64) and slab vs cyclic assignment. Light sources are
  deliberately clustered in the west third of generated worlds ("lit district"), so slab
  assignment is load-imbalanced; cyclic balances load but cuts more boundaries (more
  messages). Which effect wins is the uncertain choice the sweep resolves.
- In A: static vs dynamic schedule of the frontier.

## 7. Correctness

Integer outputs, compared byte for byte against the serial reference for: normal worlds,
**PDCRemainder-737** (737 x 40 x 37 world: 737 = 46*16+1 so the last chunk column is one
block wide, odd thread counts that do not divide the chunk count), and boundary cases
(1x1x1, all air, all stone, single torch in a corner, light source on a chunk boundary,
more threads than chunks, a 1-wide maze corridor, worlds with no light sources).

## 8. In the game (WebAssembly)

The same sources compile with `emcc -pthread`. OpenMP is not available in emscripten, so
the browser build exposes the serial version and design B (pthreads -> Web Workers over
SharedArrayBuffer). This needs the page to be cross-origin isolated (COOP/COEP headers,
set in `game/vercel.json`).
