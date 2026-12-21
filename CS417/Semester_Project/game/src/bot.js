// Practice opponent: walks toward you, jumps over steps, swings when close.
import * as THREE from 'three';
import { Player } from './player.js';

export class Bot {
  constructor(E) {
    // reuse the player physics with a dummy camera
    this.body = new Player(new THREE.PerspectiveCamera(), E);
    this.hp = 20;
    this.cool = 1.5;
    this.jumpCool = 0;
    this.strafe = Math.random() < 0.5 ? -1 : 1;
    this.strafeT = 0;
  }
  get pos() { return this.body.pos; }

  // returns damage dealt to the target this frame (0 if none)
  update(dt, target, alive) {
    const b = this.body;
    const dx = target.x - b.pos.x, dz = target.z - b.pos.z;
    const dist = Math.hypot(dx, dz);
    b.yaw = Math.atan2(-dx, -dz);
    b.keys.clear();
    this.strafeT -= dt;
    if (this.strafeT <= 0) { this.strafe = -this.strafe; this.strafeT = 1 + Math.random() * 2; }
    if (alive) {
      if (dist > 2.0) b.keys.add('KeyW');
      if (dist < 6) b.keys.add(this.strafe > 0 ? 'KeyD' : 'KeyA');
      // jump if something is in the way
      const fx = Math.floor(b.pos.x - Math.sin(b.yaw) * 0.8), fz = Math.floor(b.pos.z - Math.cos(b.yaw) * 0.8);
      this.jumpCool -= dt;
      if ((b.solid(fx, Math.floor(b.pos.y), fz) || b.inWater) && this.jumpCool <= 0) { b.keys.add('Space'); this.jumpCool = 0.4; }
    }
    const before = b.pos.clone();
    b.update(dt);
    this.moving = before.distanceTo(b.pos) > 0.001;
    this.cool -= dt;
    if (alive && dist < 2.6 && Math.abs(target.y - b.pos.y) < 2 && this.cool <= 0) {
      this.cool = 0.9 + Math.random() * 0.5;
      this.swung = true;
      return 3;
    }
    return 0;
  }
}
