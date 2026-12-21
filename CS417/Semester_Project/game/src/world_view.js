// Owns the chunk meshes and rebuilds the chunks a change can reach (light travels <= 14).
import * as THREE from 'three';
import { buildChunk, CH } from './mesher.js';

export class WorldView {
  constructor(scene, E, mats) {
    this.E = E;
    this.mats = mats;
    this.group = new THREE.Group();
    scene.add(this.group);
    this.chunks = new Map();
    this.ncx = Math.ceil(E.sx / CH);
    this.ncz = Math.ceil(E.sz / CH);
    this.tintFn = null;
  }

  buildAll() {
    for (let cx = 0; cx < this.ncx; ++cx) for (let cz = 0; cz < this.ncz; ++cz) this.rebuild(cx, cz);
  }

  rebuild(cx, cz) {
    const key = cx * 1000 + cz;
    const old = this.chunks.get(key);
    if (old) for (const m of old) { this.group.remove(m); m.geometry.dispose(); }
    const g = buildChunk(this.E, cx, cz, this.tintFn);
    const meshes = [];
    for (const pass of ['opaque', 'cutout', 'trans']) {
      if (!g[pass]) continue;
      const m = new THREE.Mesh(g[pass], this.mats[pass]);
      m.renderOrder = pass === 'trans' ? 2 : 0;
      this.group.add(m);
      meshes.push(m);
    }
    this.chunks.set(key, meshes);
  }

  // rebuild every chunk within `r` blocks of any of the given columns
  rebuildAround(points, r = 15) {
    const dirty = new Set();
    for (const [x, , z] of points) {
      const a = Math.max(0, Math.floor((x - r) / CH)), b = Math.min(this.ncx - 1, Math.floor((x + r) / CH));
      const c = Math.max(0, Math.floor((z - r) / CH)), d = Math.min(this.ncz - 1, Math.floor((z + r) / CH));
      for (let cx = a; cx <= b; ++cx) for (let cz = c; cz <= d; ++cz) dirty.add(cx * 1000 + cz);
    }
    for (const k of dirty) this.rebuild(Math.floor(k / 1000), k % 1000);
    return dirty.size;
  }

  dispose() {
    for (const ms of this.chunks.values()) for (const m of ms) { this.group.remove(m); m.geometry.dispose(); }
    this.chunks.clear();
    this.group.parent?.remove(this.group);
  }
}
