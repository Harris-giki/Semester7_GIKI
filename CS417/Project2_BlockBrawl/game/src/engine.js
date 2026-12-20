// Thin wrapper over the C++ engine compiled to WebAssembly (engine/wasm/api.cpp).
// The block and light arrays live in wasm memory; we read them through typed-array views.

export const B = {
  AIR: 0, STONE: 1, DIRT: 2, GRASS: 3, SAND: 4, WOOD: 5, LEAVES: 6, GLASS: 7, WATER: 8,
  TORCH: 9, GLOWSTONE: 10, LAVA: 11, TNT: 12, PLANKS: 13, BEDROCK: 14, OBSIDIAN: 15,
};
export const BLOCK_NAMES = ['air', 'stone', 'dirt', 'grass', 'sand', 'wood', 'leaves', 'glass', 'water',
  'torch', 'glowstone', 'lava', 'TNT', 'planks', 'bedrock', 'obsidian'];

// mirrors BLOCKS[] in engine/include/vx/world.hpp
export const OPAQUE = new Uint8Array(16);
for (const b of [1, 2, 3, 4, 5, 10, 11, 12, 13, 14, 15]) OPAQUE[b] = 1;
// blocks the player collides with
export const SOLID = new Uint8Array(16);
for (const b of [1, 2, 3, 4, 5, 6, 7, 10, 12, 13, 14, 15]) SOLID[b] = 1;

export async function loadEngine() {
  const threaded = typeof SharedArrayBuffer !== 'undefined' && self.crossOriginIsolated === true;
  const file = threaded ? 'engine.mjs' : 'engine-st.mjs';
  const url = new URL(`${import.meta.env.BASE_URL}engine/${file}`, location.href).href;
  const { default: createEngine } = await import(/* @vite-ignore */ url);
  const M = await createEngine();
  return new Engine(M, threaded);
}

export class Engine {
  constructor(M, threaded) {
    this.M = M;
    this.threaded = threaded && M._vx_threaded() === 1;
    this.cores = this.threaded ? Math.max(1, M._vx_cores()) : 1;
    this.stats = {};
  }

  init(sx, sy, sz, seed) {
    const M = this.M;
    M._vx_init(sx, sy, sz, seed >>> 0, 1);
    this.sx = sx; this.sy = sy; this.sz = sz;
    this.px = M._vx_px(); this.py = M._vx_py(); this.pz = M._vx_pz();
    const n = this.px * this.py * this.pz;
    // memory never grows (ALLOW_MEMORY_GROWTH=0), so these views stay valid until the next init
    this.blocks = M.HEAPU8.subarray(M._vx_blocks(), M._vx_blocks() + n);
    this.blk = M.HEAPU8.subarray(M._vx_blocklight(), M._vx_blocklight() + n);
    this.sky = M.HEAPU8.subarray(M._vx_skylight(), M._vx_skylight() + n);
  }

  idx(x, y, z) { return ((x + 1) * this.pz + (z + 1)) * this.py + (y + 1); }
  inside(x, y, z) { return x >= 0 && y >= 0 && z >= 0 && x < this.sx && y < this.sy && z < this.sz; }
  get(x, y, z) {
    if (!this.inside(x, y, z)) return y < 0 ? B.BEDROCK : (y >= this.sy ? B.AIR : B.BEDROCK);
    return this.blocks[this.idx(x, y, z)];
  }
  set(x, y, z, b) { return this.M._vx_set(x, y, z, b) === 1; }
  // [block light, sky light] at a cell; above the world is open sky
  light(x, y, z) {
    if (y >= this.sy) return [0, 15];
    if (!this.inside(x, y, z)) return [0, 0];
    const i = this.idx(x, y, z);
    return [this.blk[i], this.sky[i]];
  }

  // mode: 'serial' | 'cyclic' | 'slab'
  relight(mode, threads, chunk) {
    const m = mode === 'serial' || !this.threaded ? 0 : mode === 'slab' ? 2 : 1;
    const ms = this.M._vx_relight(m, threads, chunk);
    const s = this.M._vx_stat.bind(this.M);
    this.stats = {
      ms, mode: m === 0 ? 'serial' : `pthreads ×${threads} (${mode}, C${chunk})`,
      setup: s(0), prop: s(1), expanded: s(2), messages: s(3), rounds: s(4), seeds: s(5),
    };
    return this.stats;
  }

  // returns { list: [[x,y,z],...], waves, ms }
  explode(x, y, z, rays = 384, power = 4.0) {
    const M = this.M;
    const n = M._vx_explode(x, y, z, rays, power);
    const p = M._vx_destroyed() >>> 2;
    const list = [];
    for (let k = 0; k < n; ++k) {
      const i = M.HEAPU32[p + k];
      const Y = i % this.py, c = (i - Y) / this.py, Z = c % this.pz, X = (c - Z) / this.pz;
      list.push([X - 1, Y - 1, Z - 1]);
    }
    return { list, waves: M._vx_blast_waves(), ms: M._vx_blast_ms() };
  }

  // in-game benchmark on a bigger world
  benchWorld(sx, sy, sz, seed) { return this.M._vx_bench_world(sx, sy, sz, seed); }
  benchRun(mode, threads, chunk) { return this.M._vx_bench_run(mode, threads, chunk); }
  benchVerify(threads, chunk) { return this.M._vx_bench_verify(threads, chunk) === 1; }

  // highest non-air y in a column, or -1
  top(x, z) {
    for (let y = this.sy - 1; y >= 0; --y) {
      const b = this.get(x, y, z);
      if (b !== B.AIR && b !== B.TORCH) return y;
    }
    return -1;
  }
}
