// Serial reference: Dial's algorithm with one bucket per light level.
//
// Light only decreases as it moves (every step loses >= 1), so if we expand buckets from
// level 15 down to 2, every value >= k is final when bucket k is expanded. Each cell is
// expanded at most once per channel; entries whose value changed after they were pushed
// are skipped as stale.
#include <vector>

#include "light_common.hpp"

namespace vx {

using namespace detail;

const char* sched_name(OmpSched s) { return s == OmpSched::Static ? "static" : "dynamic"; }
const char* assign_name(Assign a) { return a == Assign::Slab ? "slab" : "cyclic"; }

namespace {

void dial(const World& w, uint8_t* A, std::vector<uint32_t>* Q, const int32_t* off,
          LightStats& s) {
  const uint8_t* B = w.b.data();
  for (int k = 15; k >= 2; --k) {
    std::vector<uint32_t>& q = Q[k];  // never grows while level k runs (pushes go to < k)
    for (size_t j = 0; j < q.size(); ++j) {
      const uint32_t i = q[j];
      if (A[i] != k) { ++s.stale; continue; }
      ++s.expanded;
      for (int d = 0; d < 6; ++d) {
        const uint32_t n = i + off[d];
        const int a = T.atten[B[n]];
        if (!a) continue;
        const int c = k - a;
        if (c > A[n]) {
          A[n] = (uint8_t)c;
          ++s.raised;
          if (c > 1) Q[c].push_back(n);
        }
      }
    }
    q.clear();
  }
}

}  // namespace

void light_serial(const World& w, Light& L, LightStats* st) {
  LightStats s{};
  const double t0 = now();
  L.resize(w.cells());
  uint8_t* BL = L.blk.data();
  uint8_t* SL = L.sky.data();
  std::vector<int> bottom((size_t)w.px * w.pz, 0);
  std::vector<uint32_t> QB[16], QS[16];

  for (int x = 0; x < w.sx; ++x)
    for (int z = 0; z < w.sz; ++z) bottom[col_id(w, x, z)] = sky_column(w, SL, x, z);
  for (int x = 0; x < w.sx; ++x)
    for (int z = 0; z < w.sz; ++z) {
      seed_block_column(w, BL, x, z, [&](uint32_t i, int e) { QB[e].push_back(i); ++s.seeds; });
      seed_sky_column(w, bottom.data(), x, z, [&](uint32_t i) { QS[15].push_back(i); ++s.seeds; });
    }
  const double t1 = now();

  const Offsets O(w);
  dial(w, BL, QB, O.o, s);
  dial(w, SL, QS, O.o, s);
  const double t2 = now();

  s.t_setup = t1 - t0;
  s.t_prop = t2 - t1;
  if (st) *st = s;
}

}  // namespace vx
