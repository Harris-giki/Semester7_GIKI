// Light propagation: serial reference and two parallel designs.
#pragma once
#include <cstdint>
#include <vector>

#include "vx/world.hpp"

namespace vx {

struct Light {
  std::vector<uint8_t> blk;  // block light, padded layout like World::b
  std::vector<uint8_t> sky;  // sky light
  void resize(size_t n) { blk.assign(n, 0); sky.assign(n, 0); }
};

struct LightStats {
  uint64_t seeds = 0;        // cells pushed by the seeding phase
  uint64_t expanded = 0;     // cells popped and expanded (6 neighbour relaxations each)
  uint64_t raised = 0;       // successful relaxations (light value increased)
  uint64_t stale = 0;        // popped entries skipped because the value had changed
  uint64_t messages = 0;     // design B: cross-owner (cell,value) messages
  uint64_t rounds = 0;       // design B: bulk-synchronous rounds (both channels)
  uint64_t barriers = 0;     // barriers executed per thread
  uint64_t level_size[16] = {};  // design A: frontier size per level (both channels)
  uint64_t work_max = 0;     // max over threads of cells expanded (load balance)
  double t_setup = 0;        // zero + sky columns + seeding (seconds)
  double t_prop = 0;         // propagation (seconds)
};

// Serial reference: Dial's bucket queue, levels 15..2.
void light_serial(const World& w, Light& L, LightStats* st = nullptr);

// Design A: OpenMP, shared level-synchronous frontier, atomic max on the light array.
enum class OmpSched { Static, Dynamic };
void light_omp(const World& w, Light& L, int threads, OmpSched sched = OmpSched::Static,
               LightStats* st = nullptr);

// Design B: pthreads, owner-computes column chunks, bulk-synchronous message rounds.
enum class Assign { Slab, Cyclic };
struct PtOpts {
  int threads = 4;
  int chunk = 16;              // chunk edge in columns (C x C columns, full height)
  Assign assign = Assign::Cyclic;
};
void light_pthreads(const World& w, Light& L, const PtOpts& o, LightStats* st = nullptr);

const char* sched_name(OmpSched s);
const char* assign_name(Assign a);

}  // namespace vx
