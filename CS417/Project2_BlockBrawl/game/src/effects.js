// Debris particles, primed-TNT flashing, explosion flash and screen shake.
import * as THREE from 'three';

export class Effects {
  constructor(scene) {
    this.scene = scene;
    this.parts = [];
    this.primed = new Map();  // "x,y,z" -> {mesh, t}
    this.shake = 0;
    this.flash = 0;
    this.cube = new THREE.BoxGeometry(0.18, 0.18, 0.18);
    this.primeGeo = new THREE.BoxGeometry(1.02, 1.02, 1.02);
  }

  debris(points, colorFn, max = 260) {
    const step = Math.max(1, Math.floor(points.length / max));
    for (let i = 0; i < points.length; i += step) {
      const [x, y, z] = points[i];
      const mat = new THREE.MeshBasicMaterial({ color: colorFn(points[i]), transparent: true });
      const m = new THREE.Mesh(this.cube, mat);
      m.position.set(x + 0.5, y + 0.5, z + 0.5);
      const v = new THREE.Vector3(Math.random() - 0.5, Math.random() * 0.9 + 0.3, Math.random() - 0.5).multiplyScalar(10);
      this.scene.add(m);
      this.parts.push({ m, v, life: 1.2 + Math.random() * 0.8 });
    }
  }

  prime(x, y, z, fuse) {
    const key = `${x},${y},${z}`;
    if (this.primed.has(key)) return;
    const mesh = new THREE.Mesh(this.primeGeo, new THREE.MeshBasicMaterial({ color: 0xffffff, transparent: true, opacity: 0 }));
    mesh.position.set(x + 0.5, y + 0.5, z + 0.5);
    this.scene.add(mesh);
    this.primed.set(key, { mesh, t: 0, fuse });
  }

  unprime(x, y, z) {
    const key = `${x},${y},${z}`;
    const p = this.primed.get(key);
    if (p) { this.scene.remove(p.mesh); p.mesh.material.dispose(); this.primed.delete(key); }
  }

  boom(strength) {
    this.shake = Math.min(1.2, this.shake + 0.25 + strength * 0.05);
    this.flash = 1;
  }

  update(dt, camera) {
    for (let i = this.parts.length - 1; i >= 0; --i) {
      const p = this.parts[i];
      p.life -= dt;
      p.v.y -= 22 * dt;
      p.m.position.addScaledVector(p.v, dt);
      p.m.rotation.x += dt * 5; p.m.rotation.y += dt * 4;
      p.m.material.opacity = Math.min(1, p.life);
      if (p.life <= 0) { this.scene.remove(p.m); p.m.material.dispose(); this.parts.splice(i, 1); }
    }
    for (const p of this.primed.values()) {
      p.t += dt;
      const rate = 4 + 10 * (p.t / p.fuse);
      p.mesh.material.opacity = (Math.sin(p.t * rate * Math.PI) > 0 ? 0.55 : 0);
      p.mesh.scale.setScalar(1 + Math.min(0.12, p.t / p.fuse * 0.12));
    }
    if (this.shake > 0) {
      camera.position.x += (Math.random() - 0.5) * this.shake * 0.25;
      camera.position.y += (Math.random() - 0.5) * this.shake * 0.25;
      this.shake = Math.max(0, this.shake - dt * 2.5);
    }
    this.flash = Math.max(0, this.flash - dt * 3);
  }

  clear() {
    for (const p of this.parts) { this.scene.remove(p.m); p.m.material.dispose(); }
    this.parts = [];
    for (const p of this.primed.values()) this.scene.remove(p.mesh);
    this.primed.clear();
  }
}
