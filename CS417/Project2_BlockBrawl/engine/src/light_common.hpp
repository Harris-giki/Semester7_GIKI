// Pieces shared by the serial and parallel lighting code. Everything here is a pure
// per-column or per-cell function, so all three versions seed exactly the same cells.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>

#include "vx/light.hpp"

namespace vx::detail {

inline double now() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// 6 face-neighbour offsets in the padded layout: +-y, +-z, +-x.
// Entries 0,1 stay inside the column; 2..5 move to another column.
struct Offsets {
  int32_t o[6];
  explicit Offsets(const World& w) : o{1, -1, w.dZ(), -w.dZ(), w.dX(), -w.dX()} {}
};

// Zero padded x-slices [X0, X1) of a light array (an x-slice is contiguous).
inline void zero_slices(const World& w, uint8_t* A, int X0, int X1) {
  const size_t slice = (size_t)w.py * w.pz;
  std::fill(A + (size_t)X0 * slice, A + (size_t)X1 * slice, (uint8_t)0);
}

// Sky column pass for interior column (x,z): 15 from the top down while the block is
// clear (air/glass/torch). Returns the lowest sky cell's y, or sy if the top is blocked.
inline int sky_column(const World& w, uint8_t* S, int x, int z) {
  const uint32_t base = w.idx(x, 0, z);
  int y = w.sy - 1;
  while (y >= 0 && T.skyclear[w.b[base + y]]) { S[base + y] = 15; --y; }
  return y + 1;
}

inline int col_id(const World& w, int x, int z) { return (x + 1) * w.pz + (z + 1); }

// Seed the "shell" of the sky region in column (x,z): the bottom sky cell, plus every sky
// cell whose horizontal neighbour column has its sky starting higher (so that neighbour
// cell is not sky and can receive light). bottom[] is indexed by padded column id; border
// columns hold 0 so they never cause seeding.
template <class Push>
inline void seed_sky_column(const World& w, const int* bottom, int x, int z, Push&& push) {
  const int c = col_id(w, x, z);
  const int bt = bottom[c];
  if (bt >= w.sy) return;
  const int nb = std::max(std::max(bottom[c - 1], bottom[c + 1]),
                          std::max(bottom[c - w.pz], bottom[c + w.pz]));
  const uint32_t base = w.idx(x, 0, z);
  push(base + bt);
  const int top = std::min(nb, w.sy);
  for (int y = bt + 1; y < top; ++y) push(base + y);
}

// Emitters in column (x,z): write their level and push the ones that can spread (>1).
template <class Push>
inline void seed_block_column(const World& w, uint8_t* A, int x, int z, Push&& push) {
  const uint32_t base = w.idx(x, 0, z);
  const uint8_t* B = w.b.data();
  for (int y = 0; y < w.sy; ++y) {
    const uint8_t e = T.emit[B[base + y]];
    if (e) {
      A[base + y] = e;
      if (e > 1) push(base + y, (int)e);
    }
  }
}

inline void add(LightStats& a, const LightStats& b) {
  a.seeds += b.seeds; a.expanded += b.expanded; a.raised += b.raised; a.stale += b.stale;
  a.messages += b.messages;
  for (int k = 0; k < 16; ++k) a.level_size[k] += b.level_size[k];
}

}  // namespace vx::detail
