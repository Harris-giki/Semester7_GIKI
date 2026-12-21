// Procedural 16x16 pixel-art texture atlas, drawn at start-up (no image assets).
import * as THREE from 'three';
import { B } from './engine.js';

export const TILE = 16;
export const COLS = 8, ROWS = 4;  // atlas is 128 x 64

const T = {
  stone: 0, dirt: 1, grassTop: 2, grassSide: 3, sand: 4, woodSide: 5, woodTop: 6, leaves: 7,
  glass: 8, water: 9, torch: 10, glowstone: 11, lava: 12, tntSide: 13, tntTop: 14, planks: 15,
  bedrock: 16, obsidian: 17, crack: 18,
};

// block -> [top, bottom, side] tile
export const FACE_TILES = [];
FACE_TILES[B.STONE] = [T.stone, T.stone, T.stone];
FACE_TILES[B.DIRT] = [T.dirt, T.dirt, T.dirt];
FACE_TILES[B.GRASS] = [T.grassTop, T.dirt, T.grassSide];
FACE_TILES[B.SAND] = [T.sand, T.sand, T.sand];
FACE_TILES[B.WOOD] = [T.woodTop, T.woodTop, T.woodSide];
FACE_TILES[B.LEAVES] = [T.leaves, T.leaves, T.leaves];
FACE_TILES[B.GLASS] = [T.glass, T.glass, T.glass];
FACE_TILES[B.WATER] = [T.water, T.water, T.water];
FACE_TILES[B.TORCH] = [T.torch, T.torch, T.torch];
FACE_TILES[B.GLOWSTONE] = [T.glowstone, T.glowstone, T.glowstone];
FACE_TILES[B.LAVA] = [T.lava, T.lava, T.lava];
FACE_TILES[B.TNT] = [T.tntTop, T.tntTop, T.tntSide];
FACE_TILES[B.PLANKS] = [T.planks, T.planks, T.planks];
FACE_TILES[B.BEDROCK] = [T.bedrock, T.bedrock, T.bedrock];
FACE_TILES[B.OBSIDIAN] = [T.obsidian, T.obsidian, T.obsidian];

function rng(seed) {
  let s = seed >>> 0;
  return () => {
    s = (s + 0x6d2b79f5) >>> 0;
    let t = s;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

const clamp = (v) => Math.max(0, Math.min(255, v | 0));

function paint(ctx, tile, fn, seed) {
  const r = rng(seed);
  const ox = (tile % COLS) * TILE, oy = Math.floor(tile / COLS) * TILE;
  const img = ctx.createImageData(TILE, TILE);
  for (let y = 0; y < TILE; ++y)
    for (let x = 0; x < TILE; ++x) {
      const [cr, cg, cb, ca = 255] = fn(x, y, r);
      const k = (y * TILE + x) * 4;
      img.data[k] = clamp(cr); img.data[k + 1] = clamp(cg); img.data[k + 2] = clamp(cb); img.data[k + 3] = clamp(ca);
    }
  ctx.putImageData(img, ox, oy);
}

const noisy = (base, amt) => (x, y, r) => {
  const d = (r() - 0.5) * amt;
  return [base[0] + d, base[1] + d, base[2] + d];
};

export function buildAtlas() {
  const canvas = document.createElement('canvas');
  canvas.width = COLS * TILE; canvas.height = ROWS * TILE;
  const ctx = canvas.getContext('2d');

  paint(ctx, T.stone, (x, y, r) => {
    const v = 118 + (r() - 0.5) * 34 + ((x * 7 + y * 13) % 11 === 0 ? -22 : 0);
    return [v, v, v + 4];
  }, 1);
  paint(ctx, T.dirt, noisy([121, 85, 58], 34), 2);
  paint(ctx, T.grassTop, (x, y, r) => { const d = (r() - 0.5) * 40; return [88 + d * 0.5, 150 + d, 62 + d * 0.4]; }, 3);
  paint(ctx, T.grassSide, (x, y, r) => {
    const edge = 3 + ((x * 5 + 3) % 3 === 0 ? 1 : 0);
    if (y < edge) { const d = (r() - 0.5) * 36; return [88 + d * 0.5, 150 + d, 62 + d * 0.4]; }
    const d = (r() - 0.5) * 34; return [121 + d, 85 + d, 58 + d];
  }, 4);
  paint(ctx, T.sand, noisy([219, 204, 150], 22), 5);
  paint(ctx, T.woodSide, (x, y, r) => {
    const stripe = (x % 4 === 0) ? -24 : 0; const d = (r() - 0.5) * 16 + stripe;
    return [104 + d, 78 + d, 48 + d];
  }, 6);
  paint(ctx, T.woodTop, (x, y, r) => {
    const dx = x - 7.5, dy = y - 7.5, ring = Math.floor(Math.sqrt(dx * dx + dy * dy)) % 3 === 0 ? -26 : 0;
    const d = (r() - 0.5) * 10 + ring; return [170 + d, 136 + d, 86 + d];
  }, 7);
  paint(ctx, T.leaves, (x, y, r) => {
    const v = r(); if (v < 0.18) return [0, 0, 0, 0];
    const d = (v - 0.5) * 50; return [52 + d * 0.4, 118 + d, 44 + d * 0.3, 255];
  }, 8);
  paint(ctx, T.glass, (x, y) => {
    const border = x === 0 || y === 0 || x === 15 || y === 15;
    const shine = (x === y + 3 || x === y + 4) && x > 3 && x < 12;
    if (border) return [214, 236, 245, 255];
    if (shine) return [255, 255, 255, 170];
    return [190, 225, 240, 40];
  }, 9);
  paint(ctx, T.water, (x, y, r) => { const d = (r() - 0.5) * 18 + Math.sin((x + y) * 0.8) * 8; return [44 + d, 92 + d, 196 + d, 180]; }, 10);
  paint(ctx, T.torch, (x, y, r) => {
    if (x >= 6 && x <= 9 && y >= 2 && y <= 5) return [255, 200 + r() * 55, 60, 255];  // flame
    if (x >= 7 && x <= 8 && y >= 6) return [110, 80, 46, 255];                         // stick
    return [0, 0, 0, 0];
  }, 11);
  paint(ctx, T.glowstone, (x, y, r) => {
    const v = r(); return v < 0.3 ? [255, 236, 150] : v < 0.7 ? [226, 178, 82] : [176, 120, 54];
  }, 12);
  paint(ctx, T.lava, (x, y, r) => {
    const w = Math.sin(x * 0.7 + Math.cos(y * 0.5) * 2) * 30; const d = (r() - 0.5) * 30;
    return [236 + d * 0.3, 96 + w + d, 24 + d * 0.5];
  }, 13);
  paint(ctx, T.tntSide, (x, y, r) => {
    const d = (r() - 0.5) * 20;
    if (y >= 6 && y <= 9) return (x + y) % 4 < 2 ? [30 + d, 30 + d, 30 + d] : [230, 210, 60];  // hazard band
    return (x % 4 === 0) ? [150 + d, 30, 26] : [196 + d, 44 + d * 0.3, 36];
  }, 14);
  paint(ctx, T.tntTop, (x, y, r) => {
    const dx = x - 7.5, dy = y - 7.5;
    if (dx * dx + dy * dy < 4) return [60, 50, 40];  // fuse hole
    const d = (r() - 0.5) * 20; return [182 + d, 52, 40];
  }, 15);
  paint(ctx, T.planks, (x, y, r) => {
    const seam = y % 4 === 3 ? -40 : 0; const knot = ((x + (y >> 2) * 5) % 9 === 0) ? -18 : 0;
    const d = (r() - 0.5) * 14 + seam + knot; return [176 + d, 136 + d, 82 + d];
  }, 16);
  paint(ctx, T.bedrock, (x, y, r) => { const v = r() < 0.5 ? 40 : 90 + r() * 40; return [v, v, v]; }, 17);
  paint(ctx, T.obsidian, (x, y, r) => { const d = r() * 30; return [24 + d * 0.6, 14 + d * 0.3, 40 + d]; }, 18);
  paint(ctx, T.crack, (x, y, r) => (r() < 0.22 ? [0, 0, 0, 140] : [0, 0, 0, 0]), 19);

  const tex = new THREE.CanvasTexture(canvas);
  tex.magFilter = THREE.NearestFilter;
  tex.minFilter = THREE.NearestFilter;
  tex.generateMipmaps = false;
  tex.colorSpace = THREE.SRGBColorSpace;
  return { tex, canvas };
}

// UV rectangle of a tile, inset half a texel against bleeding
export function tileUV(tile) {
  const u0 = (tile % COLS) / COLS, v0 = 1 - (Math.floor(tile / COLS) + 1) / ROWS;
  const eu = 0.5 / (COLS * TILE), ev = 0.5 / (ROWS * TILE);
  return [u0 + eu, v0 + ev, u0 + 1 / COLS - eu, v0 + 1 / ROWS - ev];
}

// small canvas icon of a block (for the hotbar)
export function iconFor(atlasCanvas, block) {
  const c = document.createElement('canvas');
  c.width = c.height = 32;
  const g = c.getContext('2d');
  g.imageSmoothingEnabled = false;
  const tile = FACE_TILES[block][2];
  g.drawImage(atlasCanvas, (tile % COLS) * TILE, Math.floor(tile / COLS) * TILE, TILE, TILE, 0, 0, 32, 32);
  return c.toDataURL();
}
