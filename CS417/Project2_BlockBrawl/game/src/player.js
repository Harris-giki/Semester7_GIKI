// First-person controller: mouse look, AABB-vs-voxel collision, swimming, voxel raycast.
import * as THREE from 'three';
import { B, SOLID } from './engine.js';

export const EYE = 1.62, HALF = 0.3, HEIGHT = 1.8;

export class Player {
  constructor(camera, E) {
    this.camera = camera;
    this.E = E;
    this.pos = new THREE.Vector3();
    this.vel = new THREE.Vector3();
    this.yaw = 0;
    this.pitch = 0;
    this.onGround = false;
    this.inWater = false;
    this.keys = new Set();
    this.walkPhase = 0;
    this.sensitivity = 0.0022;
  }

  solid(x, y, z) {
    const E = this.E;
    if (x < 0 || z < 0 || x >= E.sx || z >= E.sz) return true;  // world walls
    if (y < 0) return true;
    if (y >= E.sy) return false;
    return SOLID[E.get(x, y, z)] === 1;
  }

  // does the player box at p overlap any solid voxel?
  blocked(p) {
    const x0 = Math.floor(p.x - HALF), x1 = Math.floor(p.x + HALF - 1e-4);
    const y0 = Math.floor(p.y), y1 = Math.floor(p.y + HEIGHT - 1e-4);
    const z0 = Math.floor(p.z - HALF), z1 = Math.floor(p.z + HALF - 1e-4);
    for (let x = x0; x <= x1; ++x) for (let y = y0; y <= y1; ++y) for (let z = z0; z <= z1; ++z)
      if (this.solid(x, y, z)) return true;
    return false;
  }

  look(dx, dy) {
    this.yaw -= dx * this.sensitivity;
    this.pitch = Math.max(-1.55, Math.min(1.55, this.pitch - dy * this.sensitivity));
  }

  forward() {
    return new THREE.Vector3(-Math.sin(this.yaw) * Math.cos(this.pitch), Math.sin(this.pitch),
      -Math.cos(this.yaw) * Math.cos(this.pitch));
  }

  update(dt, frozen = false) {
    const k = this.keys;
    const E = this.E;
    const feet = E.get(Math.floor(this.pos.x), Math.floor(this.pos.y + 0.4), Math.floor(this.pos.z));
    this.inWater = feet === B.WATER;
    let fx = 0, fz = 0;
    if (!frozen) {
      if (k.has('KeyW')) fz -= 1;
      if (k.has('KeyS')) fz += 1;
      if (k.has('KeyA')) fx -= 1;
      if (k.has('KeyD')) fx += 1;
    }
    const len = Math.hypot(fx, fz) || 1;
    const speed = (k.has('ShiftLeft') ? 7.2 : 5.0) * (this.inWater ? 0.55 : 1);
    const s = Math.sin(this.yaw), c = Math.cos(this.yaw);
    const wx = (fx * c + fz * s) / len * speed, wz = (-fx * s + fz * c) / len * speed;
    const accel = this.onGround ? 14 : 4;
    this.vel.x += (wx - this.vel.x) * Math.min(1, accel * dt);
    this.vel.z += (wz - this.vel.z) * Math.min(1, accel * dt);
    if (this.inWater) {
      this.vel.y -= 6 * dt;
      this.vel.y *= 0.9;
      if (!frozen && k.has('Space')) this.vel.y = 3.2;
    } else {
      this.vel.y -= 28 * dt;
      if (!frozen && k.has('Space') && this.onGround) this.vel.y = 8.6;
    }
    this.vel.y = Math.max(this.vel.y, -40);

    // move one axis at a time, undo the step that collides
    this.onGround = false;
    for (const a of ['x', 'y', 'z']) {
      const step = this.vel[a] * dt;
      if (!step) continue;
      this.pos[a] += step;
      if (this.blocked(this.pos)) {
        if (a === 'y') {
          if (step < 0) { this.pos.y = Math.floor(this.pos.y) + 1; this.onGround = true; }
          else this.pos.y = Math.floor(this.pos.y + HEIGHT) - HEIGHT - 1e-3;
          if (this.blocked(this.pos)) this.pos.y -= step;
        } else this.pos[a] -= step;
        this.vel[a] = 0;
      }
    }
    const moving = Math.hypot(this.vel.x, this.vel.z);
    this.walkPhase += moving * dt * 1.6;
    this.camera.position.set(this.pos.x, this.pos.y + EYE, this.pos.z);
    this.camera.rotation.set(this.pitch, this.yaw, 0, 'YXZ');
  }

  // voxel DDA from the eye; returns {x,y,z,nx,ny,nz,dist} of the first non-air block
  raycast(maxDist = 6) {
    const o = this.camera.position, d = this.forward();
    let x = Math.floor(o.x), y = Math.floor(o.y), z = Math.floor(o.z);
    const sx = Math.sign(d.x), sy = Math.sign(d.y), sz = Math.sign(d.z);
    const tdx = Math.abs(1 / d.x), tdy = Math.abs(1 / d.y), tdz = Math.abs(1 / d.z);
    let tx = (sx > 0 ? x + 1 - o.x : o.x - x) * tdx;
    let ty = (sy > 0 ? y + 1 - o.y : o.y - y) * tdy;
    let tz = (sz > 0 ? z + 1 - o.z : o.z - z) * tdz;
    let nx = 0, ny = 0, nz = 0, t = 0;
    while (t <= maxDist) {
      const b = this.E.get(x, y, z);
      if (b !== B.AIR && b !== B.WATER && this.E.inside(x, y, z)) return { x, y, z, nx, ny, nz, dist: t, b };
      if (tx < ty && tx < tz) { x += sx; t = tx; tx += tdx; nx = -sx; ny = 0; nz = 0; }
      else if (ty < tz) { y += sy; t = ty; ty += tdy; nx = 0; ny = -sy; nz = 0; }
      else { z += sz; t = tz; tz += tdz; nx = 0; ny = 0; nz = -sz; }
    }
    return null;
  }

  // does a placed block at (x,y,z) overlap this player?
  overlaps(x, y, z, p = this.pos) {
    return x + 1 > p.x - HALF && x < p.x + HALF && z + 1 > p.z - HALF && z < p.z + HALF &&
      y + 1 > p.y && y < p.y + HEIGHT;
  }
}

// ray vs axis-aligned box of a player standing at p; returns distance or Infinity
export function rayHitsPlayer(origin, dir, p, pad = 0.1) {
  const min = [p.x - HALF - pad, p.y, p.z - HALF - pad], max = [p.x + HALF + pad, p.y + HEIGHT + pad, p.z + HALF + pad];
  const o = [origin.x, origin.y, origin.z], d = [dir.x, dir.y, dir.z];
  let t0 = 0, t1 = Infinity;
  for (let i = 0; i < 3; ++i) {
    if (Math.abs(d[i]) < 1e-9) { if (o[i] < min[i] || o[i] > max[i]) return Infinity; continue; }
    let a = (min[i] - o[i]) / d[i], b = (max[i] - o[i]) / d[i];
    if (a > b) [a, b] = [b, a];
    t0 = Math.max(t0, a); t1 = Math.min(t1, b);
    if (t0 > t1) return Infinity;
  }
  return t0;
}
