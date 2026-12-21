// TNT explosions: ray casting + wave-by-wave chain reaction (a level-synchronous BFS over
// the "TNT hits TNT" graph, discovered on the fly).
//
// Parallel version: the (explosion, ray) pairs of one wave are independent because every
// ray reads the blocks as they were at the start of the wave. Rays that hit the same block
// race to claim it with an atomic exchange on a per-cell flag, so each destroyed block is
// recorded once, in a thread-local list. Blocks are only changed after the wave's implicit
// barrier. The destroyed set therefore does not depend on thread count or schedule.
#ifdef _OPENMP
#include <omp.h>
#else
static inline int omp_get_thread_num() { return 0; }  // wasm build: serial fallback
#endif

#include <algorithm>
#include <cmath>

#include "light_common.hpp"  // now()
#include "vx/explode.hpp"

namespace vx {

namespace {

struct Dir { float x, y, z; };

std::vector<Dir> sphere_dirs(int n) {
  std::vector<Dir> d(n);
  const float golden = 2.39996322972865332f;  // pi * (3 - sqrt 5)
  for (int r = 0; r < n; ++r) {
    const float y = 1.0f - 2.0f * (r + 0.5f) / (float)n;
    const float rad = std::sqrt(std::max(0.0f, 1.0f - y * y));
    const float phi = golden * (float)r;
    d[r] = {std::cos(phi) * rad, y, std::sin(phi) * rad};
  }
  return d;
}

inline uint32_t mixh(uint32_t h) {
  h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
  return h;
}

// March one ray from the centre of padded cell `center`; call hit(c) for each block the
// ray still has power for after paying that block's resistance.
template <class Hit>
inline void march(const World& w, uint32_t center, int r, const Dir& d, const BlastParams& p,
                  Hit&& hit) {
  const int Y = (int)(center % (uint32_t)w.py);
  const uint32_t cz = center / (uint32_t)w.py;
  const int Z = (int)(cz % (uint32_t)w.pz), X = (int)(cz / (uint32_t)w.pz);
  float fx = X + 0.5f, fy = Y + 0.5f, fz = Z + 0.5f;
  const uint32_t u = mixh(center * 2654435761u ^ (uint32_t)r * 40503u);
  float power = p.power * (0.7f + 0.6f * (float)(u >> 8) * (1.0f / 16777216.0f));
  const uint8_t* B = w.b.data();
  for (;;) {
    const int ix = (int)std::floor(fx), iy = (int)std::floor(fy), iz = (int)std::floor(fz);
    if (ix < 0 || iy < 0 || iz < 0 || ix >= w.px || iy >= w.py || iz >= w.pz) break;
    const uint32_t c = ((uint32_t)ix * w.pz + iz) * w.py + iy;
    const uint8_t b = B[c];
    power -= 0.75f * p.step;
    if (b != AIR) power -= (T.resist[b] + 0.3f) * p.step;
    if (power <= 0.0f) break;
    if (b != AIR) hit(c);
    fx += d.x * p.step; fy += d.y * p.step; fz += d.z * p.step;
  }
}

void start(World& w, const std::vector<uint32_t>& centers, std::vector<uint32_t>& cur,
           BlastResult& res) {
  cur = centers;
  std::sort(cur.begin(), cur.end());
  cur.erase(std::unique(cur.begin(), cur.end()), cur.end());
  for (uint32_t c : cur)
    if (w.b[c] == TNT) { w.b[c] = AIR; res.destroyed.push_back(c); }
}

}  // namespace

BlastResult explode_serial(World& w, const std::vector<uint32_t>& centers, const BlastParams& p) {
  const double t0 = detail::now();
  BlastResult res;
  const std::vector<Dir> dirs = sphere_dirs(p.rays);
  std::vector<uint8_t> flag(w.cells(), 0);
  std::vector<uint32_t> cur, next, hits;
  start(w, centers, cur, res);
  while (!cur.empty() && res.waves < p.max_waves) {
    ++res.waves;
    res.explosions += cur.size();
    res.rays += (uint64_t)cur.size() * p.rays;
    hits.clear();
    for (uint32_t e : cur)
      for (int r = 0; r < p.rays; ++r)
        march(w, e, r, dirs[r], p, [&](uint32_t c) {
          if (!flag[c]) { flag[c] = 1; hits.push_back(c); }
        });
    next.clear();
    for (uint32_t c : hits) {  // apply at the end of the wave
      flag[c] = 0;
      if (w.b[c] == TNT) next.push_back(c);
      w.b[c] = AIR;
      res.destroyed.push_back(c);
    }
    cur.swap(next);
  }
  std::sort(res.destroyed.begin(), res.destroyed.end());
  res.seconds = detail::now() - t0;
  return res;
}

BlastResult explode_omp(World& w, const std::vector<uint32_t>& centers, int threads,
                        const BlastParams& p) {
  const double t0 = detail::now();
  BlastResult res;
  const int NT = threads < 1 ? 1 : threads;
  const std::vector<Dir> dirs = sphere_dirs(p.rays);
  std::vector<uint8_t> flag(w.cells(), 0);
  std::vector<uint32_t> cur, next;
  struct alignas(64) Local { std::vector<uint32_t> hits, next; };
  std::vector<Local> loc(NT);
  std::vector<size_t> off(NT + 1);
  start(w, centers, cur, res);
  uint8_t* const F = flag.data();
  while (!cur.empty() && res.waves < p.max_waves) {
    ++res.waves;
    res.explosions += cur.size();
    const int64_t R = p.rays, total = (int64_t)cur.size() * R;
    res.rays += (uint64_t)total;
#pragma omp parallel num_threads(NT)
    {
      Local& me = loc[omp_get_thread_num()];
      me.hits.clear();
      me.next.clear();
      // ray lengths differ a lot (open air vs stone), so hand out rays dynamically
#pragma omp for schedule(dynamic, 32)
      for (int64_t j = 0; j < total; ++j) {
        const int r = (int)(j % R);
        march(w, cur[(size_t)(j / R)], r, dirs[r], p, [&](uint32_t c) {
          if (__atomic_load_n(&F[c], __ATOMIC_RELAXED) == 0 &&
              __atomic_exchange_n(&F[c], (uint8_t)1, __ATOMIC_RELAXED) == 0)
            me.hits.push_back(c);
        });
      }  // implicit barrier: the wave's reads are finished before anything is destroyed
      for (uint32_t c : me.hits) {  // each hit cell is in exactly one thread's list
        F[c] = 0;
        if (w.b[c] == TNT) me.next.push_back(c);
        w.b[c] = AIR;
      }
    }
    off[0] = 0;
    for (int t = 0; t < NT; ++t) off[t + 1] = off[t] + loc[t].hits.size();
    const size_t base = res.destroyed.size();
    res.destroyed.resize(base + off[NT]);
    next.clear();
    for (int t = 0; t < NT; ++t) {
      std::copy(loc[t].hits.begin(), loc[t].hits.end(), res.destroyed.begin() + base + off[t]);
      next.insert(next.end(), loc[t].next.begin(), loc[t].next.end());
    }
    cur.swap(next);
  }
  std::sort(res.destroyed.begin(), res.destroyed.end());
  res.seconds = detail::now() - t0;
  return res;
}

}  // namespace vx
