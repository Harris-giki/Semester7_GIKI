// C API exported to JavaScript (emscripten). The game keeps one arena world in wasm memory
// and reads the block / light arrays directly from the heap (no copies).
//
// Threads in the browser: emscripten maps pthread_create onto a pool of Web Workers that
// share the wasm memory (SharedArrayBuffer). The page must be cross-origin isolated.
#include <emscripten/emscripten.h>
#ifdef __EMSCRIPTEN_PTHREADS__
#include <emscripten/threading.h>
#define VX_THREADS 1
#else
#define VX_THREADS 0  // engine-st build: no SharedArrayBuffer, so serial only
#endif

#include <chrono>
#include <memory>
#include <vector>

#include "vx/explode.hpp"
#include "vx/light.hpp"
#include "vx/world.hpp"

using namespace vx;

namespace {
World g_world;
Light g_light;
LightStats g_stats;
BlastResult g_blast;

// separate, bigger world used only by the in-game benchmark panel
std::unique_ptr<World> g_bw;
Light g_bl;

double ms_since(std::chrono::steady_clock::time_point t0) {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

double relight(const World& w, Light& L, int mode, int threads, int chunk, LightStats& st) {
  const auto t0 = std::chrono::steady_clock::now();
  if (mode == 0 || !VX_THREADS) light_serial(w, L, &st);
#if VX_THREADS
  else light_pthreads(w, L, {threads, chunk, mode == 2 ? Assign::Slab : Assign::Cyclic}, &st);
#else
  (void)threads; (void)chunk;
#endif
  return ms_since(t0);
}
}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE int vx_init(int sx, int sy, int sz, uint32_t seed, int arena) {
  g_world = World(sx, sy, sz);
  GenParams p;
  p.seed = seed;
  p.arena = arena != 0;
  p.lit_district = arena == 0;
  generate(g_world, p);
  g_light.resize(g_world.cells());
  return (int)g_world.cells();
}

EMSCRIPTEN_KEEPALIVE uint8_t* vx_blocks() { return g_world.b.data(); }
EMSCRIPTEN_KEEPALIVE uint8_t* vx_blocklight() { return g_light.blk.data(); }
EMSCRIPTEN_KEEPALIVE uint8_t* vx_skylight() { return g_light.sky.data(); }
EMSCRIPTEN_KEEPALIVE int vx_px() { return g_world.px; }
EMSCRIPTEN_KEEPALIVE int vx_py() { return g_world.py; }
EMSCRIPTEN_KEEPALIVE int vx_pz() { return g_world.pz; }
EMSCRIPTEN_KEEPALIVE int vx_cores() {
#if VX_THREADS
  return emscripten_num_logical_cores();
#else
  return 1;
#endif
}
EMSCRIPTEN_KEEPALIVE int vx_threaded() { return VX_THREADS; }

EMSCRIPTEN_KEEPALIVE int vx_get(int x, int y, int z) {
  return g_world.inside(x, y, z) ? g_world.get(x, y, z) : (y < 0 ? BEDROCK : AIR);
}
EMSCRIPTEN_KEEPALIVE int vx_set(int x, int y, int z, int b) {
  if (!g_world.inside(x, y, z) || b < 0 || b >= NUM_BLOCKS) return 0;
  g_world.set(x, y, z, (uint8_t)b);
  return 1;
}

// mode 0 = serial, 1 = pthreads cyclic, 2 = pthreads slab. Returns milliseconds.
EMSCRIPTEN_KEEPALIVE double vx_relight(int mode, int threads, int chunk) {
  return relight(g_world, g_light, mode, threads, chunk, g_stats);
}

// 0 setup ms, 1 propagation ms, 2 cells expanded, 3 messages, 4 rounds, 5 seeds
EMSCRIPTEN_KEEPALIVE double vx_stat(int which) {
  switch (which) {
    case 0: return g_stats.t_setup * 1e3;
    case 1: return g_stats.t_prop * 1e3;
    case 2: return (double)g_stats.expanded;
    case 3: return (double)g_stats.messages;
    case 4: return (double)g_stats.rounds;
    case 5: return (double)g_stats.seeds;
  }
  return 0;
}

// Explode at interior (x,y,z). Returns number of destroyed blocks; vx_destroyed() lists
// their padded indices. Serial in the browser: OpenMP is not available in emscripten.
EMSCRIPTEN_KEEPALIVE int vx_explode(int x, int y, int z, int rays, float power) {
  BlastParams p;
  p.rays = rays;
  p.power = power;
  g_blast = explode_serial(g_world, {g_world.idx(x, y, z)}, p);
  return (int)g_blast.destroyed.size();
}
EMSCRIPTEN_KEEPALIVE uint32_t* vx_destroyed() { return g_blast.destroyed.data(); }
EMSCRIPTEN_KEEPALIVE int vx_blast_waves() { return g_blast.waves; }
EMSCRIPTEN_KEEPALIVE double vx_blast_ms() { return g_blast.seconds * 1e3; }

// In-game benchmark: build a bigger world once, then time relights on it.
EMSCRIPTEN_KEEPALIVE double vx_bench_world(int sx, int sy, int sz, uint32_t seed) {
  const auto t0 = std::chrono::steady_clock::now();
  g_bw = std::make_unique<World>(sx, sy, sz);
  GenParams p;
  p.seed = seed;
  generate(*g_bw, p);
  g_bl.resize(g_bw->cells());
  return ms_since(t0);
}
EMSCRIPTEN_KEEPALIVE double vx_bench_run(int mode, int threads, int chunk) {
  if (!g_bw) return -1;
  LightStats st;
  return relight(*g_bw, g_bl, mode, threads, chunk, st);
}
// 1 if the bench world's parallel output equals the serial output (exact)
EMSCRIPTEN_KEEPALIVE int vx_bench_verify(int threads, int chunk) {
  if (!g_bw) return 0;
  Light a, b;
  LightStats st;
  light_serial(*g_bw, a, &st);
#if VX_THREADS
  light_pthreads(*g_bw, b, {threads, chunk, Assign::Cyclic}, &st);
#else
  (void)threads; (void)chunk;
  light_serial(*g_bw, b, &st);
#endif
  return a.blk == b.blk && a.sky == b.sky;
}

}  // extern "C"
