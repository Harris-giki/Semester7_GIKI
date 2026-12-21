// TNT explosions with chain reactions.
#pragma once
#include <cstdint>
#include <vector>

#include "vx/world.hpp"

namespace vx {

struct BlastParams {
  int rays = 512;        // rays per explosion (Fibonacci sphere)
  float power = 4.0f;    // base power; each ray gets power * (0.7 .. 1.3), hashed
  float step = 0.3f;     // march step in blocks
  int max_waves = 256;
};

struct BlastResult {
  std::vector<uint32_t> destroyed;  // padded cell indices, sorted
  int waves = 0;
  uint64_t explosions = 0;          // TNT detonations (including the initial ones)
  uint64_t rays = 0;
  double seconds = 0;
};

// Detonate at the given cells (padded indices). Each wave: every exploding cell casts
// `rays` rays against the world *as it was at the start of the wave*; every block a ray
// still has power for is destroyed at the end of the wave; destroyed TNT explodes in the
// next wave. The result is independent of the order rays are processed in.
BlastResult explode_serial(World& w, const std::vector<uint32_t>& centers, const BlastParams& p = {});
BlastResult explode_omp(World& w, const std::vector<uint32_t>& centers, int threads,
                        const BlastParams& p = {});

}  // namespace vx
