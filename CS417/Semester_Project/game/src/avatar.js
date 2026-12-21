// Blocky player model (original design): boxes for head, body, arms, legs, plus a name tag.
import * as THREE from 'three';

function faceTexture(skin, eye, band) {
  const c = document.createElement('canvas');
  c.width = c.height = 8;
  const g = c.getContext('2d');
  g.fillStyle = skin; g.fillRect(0, 0, 8, 8);
  g.fillStyle = band; g.fillRect(0, 0, 8, 2);        // headband
  g.fillStyle = '#fff'; g.fillRect(1, 3, 2, 2); g.fillRect(5, 3, 2, 2);
  g.fillStyle = eye; g.fillRect(2, 3, 1, 2); g.fillRect(5, 3, 1, 2);
  g.fillStyle = '#5a3a2a'; g.fillRect(3, 6, 2, 1);   // mouth
  const t = new THREE.CanvasTexture(c);
  t.magFilter = t.minFilter = THREE.NearestFilter;
  t.colorSpace = THREE.SRGBColorSpace;
  return t;
}

function nameTag(text, color) {
  const c = document.createElement('canvas');
  c.width = 256; c.height = 48;
  const g = c.getContext('2d');
  g.fillStyle = 'rgba(0,0,0,0.55)';
  g.font = '24px "Press Start 2P", monospace';
  const w = Math.min(250, g.measureText(text).width + 20);
  g.fillRect(128 - w / 2, 4, w, 40);
  g.fillStyle = color; g.textAlign = 'center'; g.textBaseline = 'middle';
  g.fillText(text, 128, 26);
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  const s = new THREE.Sprite(new THREE.SpriteMaterial({ map: t, depthTest: false, transparent: true }));
  s.scale.set(1.6, 0.3, 1);
  s.renderOrder = 10;
  return s;
}

export class Avatar {
  constructor(scene, { shirt = '#c0392b', pants = '#2c3e50', skin = '#e0ac7e', band = '#f1c40f', name = 'player' } = {}) {
    this.group = new THREE.Group();
    this.mats = [];
    const box = (w, h, d, color, map) => {
      const mat = new THREE.MeshBasicMaterial({ color: new THREE.Color(color) });
      const mats = map ? [mat, mat, mat, mat, new THREE.MeshBasicMaterial({ map }), mat] : mat;
      if (map) this.mats.push({ m: mats[4], base: new THREE.Color('#ffffff') });
      this.mats.push({ m: mat, base: new THREE.Color(color) });
      const mesh = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), mats);
      return mesh;
    };
    const pivot = (mesh, y) => { const p = new THREE.Group(); mesh.position.y = -y; p.add(mesh); return p; };

    this.legL = pivot(box(0.24, 0.7, 0.24, pants), 0.35); this.legL.position.set(-0.13, 0.7, 0);
    this.legR = pivot(box(0.24, 0.7, 0.24, pants), 0.35); this.legR.position.set(0.13, 0.7, 0);
    this.body = box(0.5, 0.66, 0.26, shirt); this.body.position.y = 1.03;
    this.armL = pivot(box(0.2, 0.64, 0.2, skin), 0.28); this.armL.position.set(-0.36, 1.32, 0);
    this.armR = pivot(box(0.2, 0.64, 0.2, skin), 0.28); this.armR.position.set(0.36, 1.32, 0);
    this.head = box(0.44, 0.44, 0.44, skin, faceTexture(skin, '#2d6cdf', band));
    this.head.position.y = 1.58;
    // the face is on +z of the box; the avatar looks along -z, so turn the head
    this.head.rotation.y = Math.PI;
    this.sword = box(0.07, 0.07, 0.75, '#cfd8dc');
    this.sword.position.set(0, -0.5, -0.3);
    this.armR.add(this.sword);
    this.tag = nameTag(name, shirt);
    this.tag.position.y = 2.15;
    this.group.add(this.legL, this.legR, this.body, this.armL, this.armR, this.head, this.tag);
    scene.add(this.group);
    this.swing = 0;
    this.hurt = 0;
  }

  // pos = feet position; light = 0..1 brightness at the avatar
  pose(pos, yaw, pitch, walkPhase, moving, light, dt) {
    this.group.position.copy(pos);
    this.group.rotation.y = yaw;
    this.head.rotation.x = -pitch * 0.8;
    const a = moving ? Math.sin(walkPhase * 3) * 0.7 : 0;
    this.legL.rotation.x = a; this.legR.rotation.x = -a;
    this.armL.rotation.x = -a * 0.8;
    this.swing = Math.max(0, this.swing - dt * 4);
    this.armR.rotation.x = a * 0.8 - Math.sin(this.swing * Math.PI) * 1.6 - (this.swing > 0 ? 0.3 : 0);
    this.hurt = Math.max(0, this.hurt - dt * 3);
    const l = Math.max(0.12, light);
    for (const { m, base } of this.mats) {
      m.color.copy(base).multiplyScalar(l);
      if (this.hurt > 0) m.color.lerp(new THREE.Color(1, 0.15, 0.15), this.hurt * 0.7);
    }
  }

  setVisible(v) { this.group.visible = v; }
  dispose() { this.group.parent?.remove(this.group); }
}
