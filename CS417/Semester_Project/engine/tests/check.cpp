// Correctness tests. All outputs are integers (light levels 0..15, block ids), so every
// comparison is exact: byte-for-byte equality of the whole padded array.
//
//  1. The serial reference itself is checked against a brute-force fixed-point iteration
//     (sweep every cell until nothing changes) on small worlds. This shares nothing with
//     the bucket algorithm except the sky-column definition.
//  2. Design A (OpenMP) and design B (pthreads) are checked against the serial reference
//     over many thread counts, schedules, chunk sizes and assignments.
//  3. Explosions: OpenMP vs serial, destroyed list and the resulting world.
//
// Case groups: normal, PDCRemainder-737 (uneven partition), boundary.
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "vx/explode.hpp"
#include "vx/light.hpp"
#include "vx/world.hpp"

using namespace vx;

static int g_pass = 0, g_fail = 0;

static void report(const std::string& group, const std::string& what, bool ok, const std::string& extra = "") {
  std::printf("[%s] %-4s %s%s%s\n", group.c_str(), ok ? "PASS" : "FAIL", what.c_str(),
              extra.empty() ? "" : "  ", extra.c_str());
  (ok ? g_pass : g_fail)++;
}

// first differing cell, for diagnostics
static std::string diff(const World& w, const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
  for (size_t i = 0; i < a.size(); ++i)
    if (a[i] != b[i]) {
      int x, y, z;
      w.decode((uint32_t)i, x, y, z);
      char buf[128];
      std::snprintf(buf, sizeof buf, "first diff at (%d,%d,%d): ref=%d got=%d", x, y, z, a[i], b[i]);
      return buf;
    }
  return "";
}

static bool same(const Light& a, const Light& b) { return a.blk == b.blk && a.sky == b.sky; }

// ---------- brute-force reference: iterate the fixed-point equation until stable ----------
static Light brute_force(const World& w) {
  Light L;
  L.resize(w.cells());
  for (int x = 0; x < w.sx; ++x)
    for (int z = 0; z < w.sz; ++z) {
      for (int y = 0; y < w.sy; ++y) L.blk[w.idx(x, y, z)] = T.emit[w.get(x, y, z)];
      for (int y = w.sy - 1; y >= 0 && T.skyclear[w.get(x, y, z)]; --y) L.sky[w.idx(x, y, z)] = 15;
    }
  const int32_t off[6] = {1, -1, w.dZ(), -w.dZ(), w.dX(), -w.dX()};
  for (std::vector<uint8_t>* A : {&L.blk, &L.sky}) {
    bool changed = true;
    while (changed) {
      changed = false;
      for (int x = 0; x < w.sx; ++x)
        for (int z = 0; z < w.sz; ++z)
          for (int y = 0; y < w.sy; ++y) {
            const uint32_t v = w.idx(x, y, z);
            const int a = T.atten[w.b[v]];
            if (!a) continue;
            for (int d = 0; d < 6; ++d) {
              const int c = (int)(*A)[v + off[d]] - a;
              if (c > (*A)[v]) { (*A)[v] = (uint8_t)c; changed = true; }
            }
          }
    }
  }
  return L;
}

// ---------- worlds ----------
static World gen(int sx, int sy, int sz, uint32_t seed, bool arena = false) {
  World w(sx, sy, sz);
  GenParams p;
  p.seed = seed;
  p.arena = arena;
  generate(w, p);
  return w;
}

// stone block with a sealed air room inside (no sky reaches it)
static World dark_room(int sx, int sy, int sz) {
  World w(sx, sy, sz);
  w.fill(STONE);
  for (int x = 0; x < sx; ++x)
    for (int z = 0; z < sz; ++z)
      for (int y = 0; y < sy - 1; ++y) w.set(x, y, z, AIR);  // top layer stays stone
  return w;
}

// 1-wide serpentine corridor through stone, lit by one glowstone at the entrance
static World maze(int n, int h) {
  World w(n, h, n);
  w.fill(STONE);
  for (int z = 0; z < n; z += 2) {
    for (int x = 0; x < n; ++x) w.set(x, 1, z, AIR);
    if (z + 1 < n) w.set(((z / 2) % 2 == 0) ? n - 1 : 0, 1, z + 1, AIR);
  }
  w.set(0, 1, 0, GLOWSTONE);
  return w;
}

// ---------- lighting checks ----------
static void check_light(const std::string& group, const std::string& name, const World& w,
                        const std::vector<int>& threads, const std::vector<int>& chunks,
                        bool brute = false) {
  Light ref;
  LightStats rs;
  light_serial(w, ref, &rs);
  char dims[96];
  std::snprintf(dims, sizeof dims, "%dx%dx%d", w.sx, w.sy, w.sz);
  if (brute) {
    Light bf = brute_force(w);
    report(group, name + " " + dims + " serial == brute-force fixed point", same(ref, bf),
           same(ref, bf) ? "" : diff(w, bf.blk, ref.blk) + " / sky " + diff(w, bf.sky, ref.sky));
  }
  for (int t : threads)
    for (OmpSched s : {OmpSched::Static, OmpSched::Dynamic}) {
      Light L;
      light_omp(w, L, t, s);
      const bool ok = same(ref, L);
      report(group, name + " " + dims + " omp T=" + std::to_string(t) + " " + sched_name(s), ok,
             ok ? "" : diff(w, ref.blk, L.blk) + " / sky " + diff(w, ref.sky, L.sky));
    }
  for (int t : threads)
    for (int c : chunks)
      for (Assign a : {Assign::Slab, Assign::Cyclic}) {
        Light L;
        LightStats st;
        light_pthreads(w, L, {t, c, a}, &st);
        const bool ok = same(ref, L);
        char extra[128];
        std::snprintf(extra, sizeof extra, "rounds=%llu msgs=%llu", (unsigned long long)st.rounds,
                      (unsigned long long)st.messages);
        report(group,
               name + " " + dims + " pthreads T=" + std::to_string(t) + " C=" + std::to_string(c) +
                   " " + assign_name(a),
               ok, ok ? std::string(extra) : diff(w, ref.blk, L.blk) + " / sky " + diff(w, ref.sky, L.sky));
      }
}

// ---------- explosion checks ----------
static void check_blast(const std::string& group, const std::string& name, const World& w0,
                        const std::vector<uint32_t>& centers, const std::vector<int>& threads) {
  World ws = w0;
  BlastResult rs = explode_serial(ws, centers);
  for (int t : threads) {
    World wp = w0;
    BlastResult rp = explode_omp(wp, centers, t);
    const bool ok = rp.destroyed == rs.destroyed && wp.b == ws.b && rp.waves == rs.waves;
    char extra[128];
    std::snprintf(extra, sizeof extra, "destroyed=%zu waves=%d explosions=%llu", rs.destroyed.size(),
                  rs.waves, (unsigned long long)rs.explosions);
    report(group, name + " explode omp T=" + std::to_string(t), ok, extra);
  }
}

static void tnt_cube(World& w, int cx, int cy, int cz, int r) {
  for (int x = cx - r; x < cx + r; ++x)
    for (int y = cy - r; y < cy + r; ++y)
      for (int z = cz - r; z < cz + r; ++z)
        if (w.inside(x, y, z)) w.set(x, y, z, TNT);
}

int main() {
  const std::vector<int> T_all = {1, 2, 3, 4, 7, 8, 10};
  const std::vector<int> C_all = {1, 8, 16, 32};

  // ===== normal inputs =====
  check_light("normal", "terrain seed=1", gen(128, 64, 128, 1), T_all, C_all);
  check_light("normal", "arena seed=7", gen(96, 48, 96, 7, true), T_all, C_all);
  check_light("normal", "small terrain seed=3", gen(40, 32, 40, 3), {2, 4}, {8, 16}, /*brute=*/true);
  check_light("normal", "small arena seed=11", gen(48, 40, 48, 11, true), {3, 8}, {16}, true);
  {
    World w = gen(96, 48, 96, 5);
    tnt_cube(w, 48, 20, 48, 5);
    check_blast("normal", "terrain 96x48x96 + 10^3 TNT", w, {w.idx(48, 20, 48)}, {1, 2, 4, 8, 10});
  }

  // ===== PDCRemainder-737: uneven partition =====
  // 737 = 46*16 + 1 -> with 16-column chunks the last chunk row is 1 column wide;
  // 37 = 2*16 + 5; 47 x 3 = 141 chunks, not divisible by 2, 4, 8, 10 (or by 3 with slab
  // sizes 47/47/47 but cells per thread differ). Odd thread counts 3, 5, 7 are included.
  {
    World w = gen(737, 40, 37, 737);
    check_light("PDCRemainder-737", "terrain", w, {2, 3, 4, 5, 7, 8, 10}, {7, 16, 37});
    World b = w;
    for (int x = 5; x < 737; x += 61) tnt_cube(b, x, 15, 18, 2);
    std::vector<uint32_t> c;
    for (int x = 5; x < 737; x += 61) c.push_back(b.idx(x, 15, 18));
    check_blast("PDCRemainder-737", "terrain 737x40x37 + 13 TNT clusters", b, c, {2, 3, 5, 7, 8});
  }

  // ===== boundary cases =====
  {
    World a(1, 1, 1);  // single air cell: sky 15
    check_light("boundary", "1x1x1 air", a, {1, 2, 4}, {1, 16}, true);
    World t(1, 1, 1);
    t.set(0, 0, 0, TORCH);
    check_light("boundary", "1x1x1 torch", t, {1, 2, 4}, {1, 16}, true);
    World s(1, 1, 1);
    s.set(0, 0, 0, STONE);
    check_light("boundary", "1x1x1 stone", s, {1, 2}, {1}, true);
  }
  check_light("boundary", "all air", World(20, 20, 20), {1, 3, 8}, {4, 16}, true);
  {
    World w(20, 20, 20);
    w.fill(STONE);
    check_light("boundary", "all stone (no light at all)", w, {1, 3, 8}, {4, 16}, true);
  }
  {
    World w = dark_room(33, 17, 33);
    w.set(0, 0, 0, TORCH);  // emitter in the world corner, against the padding
    check_light("boundary", "dark room, torch in corner", w, {1, 2, 5, 8}, {1, 8, 16}, true);
  }
  {
    World w = dark_room(64, 16, 64);
    w.set(15, 5, 31, GLOWSTONE);  // x = 15 | 16 is a chunk edge for C = 16 and C = 8
    w.set(16, 5, 32, TORCH);
    w.set(31, 5, 16, LAVA);
    check_light("boundary", "dark room, sources on chunk edges", w, {2, 4, 8}, {8, 16}, true);
  }
  {
    World w = dark_room(40, 10, 40);  // no emitters, no sky: everything stays 0
    check_light("boundary", "dark room, no sources", w, {1, 4}, {16}, true);
  }
  check_light("boundary", "more threads than chunks (1 chunk)", gen(16, 16, 16, 2), {4, 8, 10}, {16, 64});
  check_light("boundary", "1-wide maze corridor (long chain)", maze(31, 3), {2, 4, 7}, {1, 4, 16}, true);
  {
    World w = dark_room(24, 12, 24);  // water/leaves/glass attenuation
    for (int x = 0; x < 24; ++x)
      for (int z = 0; z < 24; ++z) w.set(x, 3, z, (x + z) % 3 == 0 ? WATER : (x % 2 ? LEAVES : GLASS));
    w.set(12, 3, 12, GLOWSTONE);
    check_light("boundary", "mixed attenuation 1/2/3", w, {2, 3, 8}, {4, 16}, true);
  }
  {
    World w = gen(48, 32, 48, 9);
    w.set(0, 31, 0, TNT);  // TNT in the top corner, rays leave the world immediately
    check_blast("boundary", "TNT in world corner", w, {w.idx(0, 31, 0)}, {1, 3, 8});
    World s(16, 16, 16);
    s.set(8, 8, 8, TNT);  // TNT alone in air: destroys only itself
    check_blast("boundary", "single TNT in air", s, {s.idx(8, 8, 8)}, {1, 4});
    World q(16, 16, 16);
    q.fill(WATER);
    q.set(8, 8, 8, TNT);  // water absorbs the blast
    check_blast("boundary", "TNT under water", q, {q.idx(8, 8, 8)}, {1, 4});
    World e(8, 8, 8);
    check_blast("boundary", "explosion with no centres", e, {}, {1, 4});
  }

  std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
