// World storage and the deterministic terrain generator.
//
// The generator is "pull" style: each (x,z) column decides every one of its own cells by
// looking at pure functions of the coordinates (height of nearby columns, noise, hashes).
// No column ever writes another column, so the x loop parallelises with no races and the
// result does not depend on the thread count.
#include "vx/world.hpp"

#include <algorithm>
#include <cmath>

namespace vx {

World::World(int sx_, int sy_, int sz_)
    : sx(sx_), sy(sy_), sz(sz_), px(sx_ + 2), py(sy_ + 2), pz(sz_ + 2),
      b((size_t)(sx_ + 2) * (sy_ + 2) * (sz_ + 2), BEDROCK) {
  fill(AIR);
}

void World::fill(uint8_t v) {
  for (int x = 0; x < sx; ++x)
    for (int z = 0; z < sz; ++z) {
      uint8_t* c = &b[idx(x, 0, z)];
      std::fill(c, c + sy, v);
    }
}

uint64_t checksum(const uint8_t* data, size_t n) {
  uint64_t h = 1469598103934665603ull;
  for (size_t i = 0; i < n; ++i) { h ^= data[i]; h *= 1099511628211ull; }
  return h;
}

namespace {

inline uint32_t mix(uint32_t h) {
  h ^= h >> 16; h *= 0x7feb352du;
  h ^= h >> 15; h *= 0x846ca68bu;
  h ^= h >> 16;
  return h;
}
inline uint32_t hash2(int x, int z, uint32_t s) {
  return mix((uint32_t)x * 0x9E3779B1u ^ mix((uint32_t)z * 0x85EBCA77u ^ s));
}
inline uint32_t hash3(int x, int y, int z, uint32_t s) {
  return mix(hash2(x, z, s) ^ ((uint32_t)y * 0xC2B2AE3Du));
}
inline float u01(uint32_t h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }
inline float fade(float t) { return t * t * (3.0f - 2.0f * t); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

float vnoise2(float x, float z, uint32_t s) {
  int xi = (int)x, zi = (int)z;
  float tx = fade(x - xi), tz = fade(z - zi);
  float a = u01(hash2(xi, zi, s)), b = u01(hash2(xi + 1, zi, s));
  float c = u01(hash2(xi, zi + 1, s)), d = u01(hash2(xi + 1, zi + 1, s));
  return lerp(lerp(a, b, tx), lerp(c, d, tx), tz);
}

float vnoise3(float x, float y, float z, uint32_t s) {
  int xi = (int)x, yi = (int)y, zi = (int)z;
  float tx = fade(x - xi), ty = fade(y - yi), tz = fade(z - zi);
  float v[2];
  for (int k = 0; k < 2; ++k) {
    float a = u01(hash3(xi, yi + k, zi, s)), b = u01(hash3(xi + 1, yi + k, zi, s));
    float c = u01(hash3(xi, yi + k, zi + 1, s)), d = u01(hash3(xi + 1, yi + k, zi + 1, s));
    v[k] = lerp(lerp(a, b, tx), lerp(c, d, tx), tz);
  }
  return lerp(v[0], v[1], ty);
}

struct Gen {
  const World& w;
  GenParams p;
  int water;

  int height(int x, int z) const {
    float n = 0.60f * vnoise2(x / 48.0f, z / 48.0f, p.seed) +
              0.30f * vnoise2(x / 16.0f, z / 16.0f, p.seed + 1) +
              0.10f * vnoise2(x / 6.0f, z / 6.0f, p.seed + 2);
    float base = p.arena ? 0.34f : 0.28f, amp = p.arena ? 0.22f : 0.40f;
    int h = (int)(w.sy * base + (n - 0.25f) * w.sy * amp);
    return std::clamp(h, 2, std::max(2, w.sy - 10));
  }
  bool lit(int x) const { return p.lit_district && x < w.sx / 3; }
  bool cave(int x, int y, int z, int h) const {
    if (y < 1 || y >= h - 2) return false;
    float n = 0.75f * vnoise3(x / 14.0f, y / 9.0f, z / 14.0f, p.seed + 7) +
              0.25f * vnoise3(x / 5.0f, y / 5.0f, z / 5.0f, p.seed + 8);
    return n > (p.arena ? 0.70f : 0.64f);
  }
  // a tree trunk stands on column (x,z)?  returns trunk height or 0
  int tree(int x, int z) const {
    if (x < 2 || z < 2 || x >= w.sx - 2 || z >= w.sz - 2) return 0;
    uint32_t h = hash2(x, z, p.seed ^ 0x7ee5u);
    if (h % 1000 >= (p.arena ? 18u : 12u)) return 0;
    int g = height(x, z);
    if (g <= water + 1 || g + 8 >= w.sy) return 0;
    return 4 + (int)((h >> 10) & 1);
  }
  bool torch(int x, int z, int g) const {
    if (g <= water || g + 2 >= w.sy || tree(x, z)) return false;
    uint32_t rate = lit(x) ? 40u : (p.arena ? 90u : 400u);
    return hash2(x, z, p.seed ^ 0x70cu) % rate == 0;
  }

  void column(World& out, int x, int z) const {
    const int g = height(x, z);
    uint8_t* c = &out.b[out.idx(x, 0, z)];
    for (int y = 0; y < w.sy; ++y) {
      uint8_t v = AIR;
      if (y == 0) v = BEDROCK;
      else if (y < g - 3) v = STONE;
      else if (y < g) v = DIRT;
      else if (y == g) v = (g <= water + 1) ? SAND : GRASS;
      else if (y <= water) v = WATER;
      if (v != BEDROCK && v != WATER && y <= g && cave(x, y, z, g)) {
        v = AIR;
        if (y <= 3 && lit(x)) v = LAVA;
        else if (lit(x) && !cave(x, y + 1, z, g) && hash3(x, y, z, p.seed ^ 0x9105u) % 100 < 4)
          v = GLOWSTONE;  // glowing cave ceiling
      }
      c[y] = v;
    }
    if (torch(x, z, g)) c[g + 1] = TORCH;
    // trees: trunk in own column, leaves pulled from trunks within 2 columns
    if (int th = tree(x, z)) for (int y = g + 1; y <= g + th; ++y) c[y] = WOOD;
    for (int dx = -2; dx <= 2; ++dx)
      for (int dz = -2; dz <= 2; ++dz) {
        int tx = x + dx, tz = z + dz;
        int th = tree(tx, tz);
        if (!th) continue;
        int tg = height(tx, tz), top = tg + th;
        for (int y = top - 2; y <= top + 1; ++y) {
          int r = (y >= top) ? 1 : 2;
          if (std::abs(dx) > r || std::abs(dz) > r) continue;
          if (r == 2 && std::abs(dx) == 2 && std::abs(dz) == 2 &&
              (hash3(tx + dx, y, tz + dz, p.seed) & 1))
            continue;
          if (y >= 0 && y < w.sy && c[y] == AIR) c[y] = LEAVES;
        }
      }
  }
};

}  // namespace

void generate(World& w, const GenParams& p) {
  Gen g{w, p, (int)(w.sy * (p.arena ? 0.24f : 0.30f))};
#pragma omp parallel for schedule(dynamic, 2)
  for (int x = 0; x < w.sx; ++x)
    for (int z = 0; z < w.sz; ++z) g.column(w, x, z);
}

}  // namespace vx
