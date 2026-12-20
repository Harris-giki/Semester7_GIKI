// BlockBrawl voxel engine: world storage, block table, terrain generator.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vx {

enum Block : uint8_t {
  AIR = 0, STONE, DIRT, GRASS, SAND, WOOD, LEAVES, GLASS, WATER,
  TORCH, GLOWSTONE, LAVA, TNT, PLANKS, BEDROCK, OBSIDIAN, NUM_BLOCKS
};

// emit:   light the block gives off (0..15)
// atten:  light lost when light enters this block; 0 = opaque (no light enters)
// resist: blast resistance used by explosions
struct BlockInfo { const char* name; uint8_t emit; uint8_t atten; float resist; };

inline constexpr BlockInfo BLOCKS[NUM_BLOCKS] = {
  {"air",       0, 1, 0.0f},
  {"stone",     0, 0, 6.0f},
  {"dirt",      0, 0, 0.5f},
  {"grass",     0, 0, 0.6f},
  {"sand",      0, 0, 0.5f},
  {"wood",      0, 0, 2.0f},
  {"leaves",    0, 2, 0.2f},
  {"glass",     0, 1, 0.3f},
  {"water",     0, 3, 100.0f},
  {"torch",    14, 1, 0.0f},
  {"glowstone",15, 0, 0.3f},
  {"lava",     15, 0, 100.0f},
  {"tnt",       0, 0, 0.0f},
  {"planks",    0, 0, 3.0f},
  {"bedrock",   0, 0, 1e9f},
  {"obsidian",  0, 0, 1200.0f},
};

// 256-entry copies so the hot loops index with a raw byte and never bounds-check.
struct Tables {
  uint8_t emit[256];
  uint8_t atten[256];
  uint8_t skyclear[256];  // sky light passes straight down at full strength
  float resist[256];
  constexpr Tables() : emit{}, atten{}, skyclear{}, resist{} {
    for (int b = 0; b < NUM_BLOCKS; ++b) {
      emit[b] = BLOCKS[b].emit;
      atten[b] = BLOCKS[b].atten;
      skyclear[b] = BLOCKS[b].atten == 1 ? 1 : 0;  // air, glass, torch
      resist[b] = BLOCKS[b].resist;
    }
    for (int b = NUM_BLOCKS; b < 256; ++b) resist[b] = 1e9f;
  }
};
inline constexpr Tables T{};

// Padded world. Interior coordinates are 0..s-1; storage has a one-cell BEDROCK border
// so neighbour lookups never leave the array. Layout is column-major: y is fastest,
// then z, then x, so one (x,z) column is contiguous and an x-slab is one memory range.
struct World {
  int sx = 0, sy = 0, sz = 0;  // interior size (x, height, z)
  int px = 0, py = 0, pz = 0;  // padded size
  std::vector<uint8_t> b;      // blocks

  World() = default;
  World(int sx_, int sy_, int sz_);

  size_t cells() const { return (size_t)px * py * pz; }
  size_t interior_cells() const { return (size_t)sx * sy * sz; }
  uint32_t idx(int x, int y, int z) const {
    return (uint32_t)(((size_t)(x + 1) * pz + (z + 1)) * py + (y + 1));
  }
  // index of the bottom (y = -1, border) cell of padded column (X, Z), X/Z padded coords
  uint32_t col_base(int X, int Z) const { return (uint32_t)(((size_t)X * pz + Z) * py); }
  int32_t dY() const { return 1; }
  int32_t dZ() const { return py; }
  int32_t dX() const { return py * pz; }
  bool inside(int x, int y, int z) const {
    return x >= 0 && y >= 0 && z >= 0 && x < sx && y < sy && z < sz;
  }
  uint8_t get(int x, int y, int z) const { return b[idx(x, y, z)]; }
  void set(int x, int y, int z, uint8_t v) { b[idx(x, y, z)] = v; }
  // padded index -> interior coordinates
  void decode(uint32_t i, int& x, int& y, int& z) const {
    y = (int)(i % py) - 1;
    uint32_t c = i / py;
    z = (int)(c % pz) - 1;
    x = (int)(c / pz) - 1;
  }
  void fill(uint8_t v);  // interior only
};

struct GenParams {
  uint32_t seed = 1;
  bool arena = false;         // flatter, smaller terrain used by the game
  bool lit_district = true;   // cluster light sources in the west third (load imbalance)
};

// Deterministic terrain: same seed -> same world on every machine (native and wasm).
// Parallel over x with OpenMP when compiled with -fopenmp; serial otherwise.
void generate(World& w, const GenParams& p);

// FNV-1a over the whole padded array, for quick equality reports.
uint64_t checksum(const uint8_t* data, size_t n);

}  // namespace vx
