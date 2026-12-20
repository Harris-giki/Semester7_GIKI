// Design A: OpenMP, one shared frontier per light level, atomic max on the light array.
//
// Level-synchronous version of Dial's algorithm (delta-stepping with delta = 1):
//   for k = 15..2:
//     single : prefix-sum the threads' bucket-k sizes -> offsets
//     all    : copy own bucket k into the shared frontier G at its offset   (gather)
//     for    : expand G in parallel; raise neighbours with a CAS loop (atomic max),
//              push raised cells into the *thread-local* bucket of their new level
//
// Ownership: any thread may write any light cell, so every write is a CAS. Correctness:
// when level k runs, every value >= k is final (all raises at level k produce values < k),
// so the stale check "A[i] != k" is stable during the level, and no cell is expanded twice.
#include <omp.h>

#include <vector>

#include "light_common.hpp"

namespace vx {

using namespace detail;

void light_omp(const World& w, Light& L, int threads, OmpSched sched, LightStats* st) {
  const double t0 = now();
  const size_t N = w.cells();
  if (L.blk.size() != N) { L.blk.resize(N); L.sky.resize(N); }
  uint8_t* const BL = L.blk.data();
  uint8_t* const SL = L.sky.data();
  const uint8_t* const B = w.b.data();
  const int NT = threads < 1 ? 1 : threads;

  struct alignas(64) Local {
    std::vector<uint32_t> q[2][16];  // [channel][level]
    LightStats s;
  };
  std::vector<Local> loc(NT);
  std::vector<int> bottom((size_t)w.px * w.pz, 0);
  std::vector<uint32_t> G;                                  // shared frontier
  std::vector<size_t> offs((size_t)2 * 16 * (NT + 1), 0);  // one offset row per (ch, level)
  uint64_t lvl[16] = {};
  double t1 = 0;
  const Offsets O(w);

  if (sched == OmpSched::Static) omp_set_schedule(omp_sched_static, 0);
  else omp_set_schedule(omp_sched_dynamic, 512);

#pragma omp parallel num_threads(NT)
  {
    const int t = omp_get_thread_num();
    Local& me = loc[t];

    // --- setup: zero, sky columns, seeds (regular, data-parallel) ---
#pragma omp for schedule(static)
    for (int X = 0; X < w.px; ++X) { zero_slices(w, BL, X, X + 1); zero_slices(w, SL, X, X + 1); }
#pragma omp for schedule(static)
    for (int x = 0; x < w.sx; ++x)
      for (int z = 0; z < w.sz; ++z) bottom[col_id(w, x, z)] = sky_column(w, SL, x, z);
#pragma omp for schedule(static)
    for (int x = 0; x < w.sx; ++x)
      for (int z = 0; z < w.sz; ++z) {
        seed_block_column(w, BL, x, z, [&](uint32_t i, int e) { me.q[0][e].push_back(i); ++me.s.seeds; });
        seed_sky_column(w, bottom.data(), x, z, [&](uint32_t i) { me.q[1][15].push_back(i); ++me.s.seeds; });
      }
#pragma omp single
    t1 = now();

    // --- propagation: level-synchronous buckets ---
    for (int ch = 0; ch < 2; ++ch) {
      uint8_t* const A = ch ? SL : BL;
      for (int k = 15; k >= 2; --k) {
        size_t* off = &offs[((size_t)ch * 16 + k) * (NT + 1)];
#pragma omp single
        {
          off[0] = 0;
          for (int u = 0; u < NT; ++u) off[u + 1] = off[u] + loc[u].q[ch][k].size();
          if (G.size() < off[NT]) G.resize(off[NT]);
          lvl[k] += off[NT];
        }  // implicit barrier: offsets and G visible to all
        const size_t total = off[NT];
        if (total == 0) continue;
        std::vector<uint32_t>& mine = me.q[ch][k];
        std::copy(mine.begin(), mine.end(), G.begin() + off[t]);
        mine.clear();
#pragma omp barrier
#pragma omp for schedule(runtime)
        for (size_t j = 0; j < total; ++j) {
          const uint32_t i = G[j];
          if (__atomic_load_n(&A[i], __ATOMIC_RELAXED) != k) { ++me.s.stale; continue; }
          ++me.s.expanded;
          for (int d = 0; d < 6; ++d) {
            const uint32_t n = i + O.o[d];
            const int a = T.atten[B[n]];
            if (!a) continue;
            const int c = k - a;
            if (c <= 0) continue;
            uint8_t cur = __atomic_load_n(&A[n], __ATOMIC_RELAXED);
            while (c > cur) {  // atomic max: retry only while we would still raise it
              if (__atomic_compare_exchange_n(&A[n], &cur, (uint8_t)c, true, __ATOMIC_RELAXED,
                                              __ATOMIC_RELAXED)) {
                ++me.s.raised;
                if (c > 1) me.q[ch][c].push_back(n);
                break;
              }
            }
          }
        }  // implicit barrier: level k done everywhere
      }
    }
  }
  const double t2 = now();

  if (st) {
    LightStats s{};
    for (auto& l : loc) { add(s, l.s); s.work_max = std::max(s.work_max, l.s.expanded); }
    for (int k = 0; k < 16; ++k) s.level_size[k] = lvl[k];
    s.barriers = 3 + 2 * 14 * 3;  // setup fors + (single, barrier, for) per level per channel
    s.t_setup = t1 - t0;
    s.t_prop = t2 - t1;
    *st = s;
  }
}

}  // namespace vx
