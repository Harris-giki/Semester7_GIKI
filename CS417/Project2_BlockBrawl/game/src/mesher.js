// Chunk meshing with smooth lighting + ambient occlusion, reading the light arrays the
// C++ engine produced. One chunk = CH x CH columns, full height. Three passes per chunk:
// opaque, cutout (leaves, torches) and translucent (glass, water).
import * as THREE from 'three';
import { B, OPAQUE } from './engine.js';
import { FACE_TILES, tileUV } from './textures.js';

export const CH = 16;

// faces: normal, 4 corners CCW seen from outside, tile slot (0 top, 1 bottom, 2 side)
const FACES = [
  { n: [1, 0, 0], c: [[1, 0, 1], [1, 0, 0], [1, 1, 0], [1, 1, 1]], slot: 2, shade: 0.8 },
  { n: [-1, 0, 0], c: [[0, 0, 0], [0, 0, 1], [0, 1, 1], [0, 1, 0]], slot: 2, shade: 0.8 },
  { n: [0, 1, 0], c: [[0, 1, 1], [1, 1, 1], [1, 1, 0], [0, 1, 0]], slot: 0, shade: 1.0 },
  { n: [0, -1, 0], c: [[0, 0, 0], [1, 0, 0], [1, 0, 1], [0, 0, 1]], slot: 1, shade: 0.55 },
  { n: [0, 0, 1], c: [[0, 0, 1], [1, 0, 1], [1, 1, 1], [0, 1, 1]], slot: 2, shade: 0.9 },
  { n: [0, 0, -1], c: [[1, 0, 0], [0, 0, 0], [0, 1, 0], [1, 1, 0]], slot: 2, shade: 0.9 },
];
const QUAD_UV = [[0, 0], [1, 0], [1, 1], [0, 1]];
const AO_CURVE = [0.5, 0.68, 0.84, 1.0];

const vertexShader = /* glsl */ `
attribute vec2 light;
attribute float ao;
attribute vec3 tint;
varying vec2 vUv;
varying vec2 vLight;
varying float vAo;
varying vec3 vTint;
varying float vDepth;
void main() {
  vUv = uv; vLight = light; vAo = ao; vTint = tint;
  vec4 mv = modelViewMatrix * vec4(position, 1.0);
  vDepth = -mv.z;
  gl_Position = projectionMatrix * mv;
}`;

const fragmentShader = /* glsl */ `
uniform sampler2D atlas;
uniform float day;
uniform vec3 fogColor;
uniform float fogNear;
uniform float fogFar;
uniform float alphaTest;
uniform float opacity;
varying vec2 vUv;
varying vec2 vLight;
varying float vAo;
varying vec3 vTint;
varying float vDepth;
float curve(float l) { return pow(0.80, 15.0 * (1.0 - l)); }
void main() {
  vec4 t = texture2D(atlas, vUv);
  if (t.a < alphaTest) discard;
  // vLight.x = block light, vLight.y = sky light (0..1). light < 0 marks emissive faces.
  vec3 col;
  if (vLight.x < 0.0) col = vec3(1.0);
  else {
    vec3 torch = vec3(1.0, 0.80, 0.55) * curve(vLight.x);
    vec3 sky = mix(vec3(0.42, 0.50, 0.85), vec3(1.0), day) * curve(vLight.y) * mix(0.32, 1.0, day);
    col = max(max(torch, sky), vec3(0.035)) * vAo;
  }
  vec3 c = t.rgb * col * vTint;
  float f = smoothstep(fogNear, fogFar, vDepth);
  gl_FragColor = vec4(mix(c, fogColor, f), t.a * opacity);
  #include <colorspace_fragment>
}`;

export function makeMaterials(atlasTex) {
  const common = () => ({
    atlas: { value: atlasTex }, day: { value: 0.15 }, fogColor: { value: new THREE.Color(0x0b1026) },
    fogNear: { value: 40 }, fogFar: { value: 110 },
  });
  const opaque = new THREE.ShaderMaterial({
    uniforms: { ...common(), alphaTest: { value: 0.0 }, opacity: { value: 1.0 } }, vertexShader, fragmentShader,
  });
  const cutout = new THREE.ShaderMaterial({
    uniforms: { ...common(), alphaTest: { value: 0.5 }, opacity: { value: 1.0 } }, vertexShader, fragmentShader,
    side: THREE.DoubleSide,
  });
  const trans = new THREE.ShaderMaterial({
    uniforms: { ...common(), alphaTest: { value: 0.01 }, opacity: { value: 1.0 } }, vertexShader, fragmentShader,
    transparent: true, depthWrite: false,
  });
  // share uniform objects so one update changes all three
  for (const k of ['atlas', 'day', 'fogColor', 'fogNear', 'fogFar']) {
    cutout.uniforms[k] = opaque.uniforms[k];
    trans.uniforms[k] = opaque.uniforms[k];
  }
  return { opaque, cutout, trans };
}

class Buf {
  constructor() { this.pos = []; this.uv = []; this.light = []; this.ao = []; this.tint = []; this.idx = []; this.n = 0; }
  geometry() {
    if (!this.n) return null;
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(this.pos, 3));
    g.setAttribute('uv', new THREE.Float32BufferAttribute(this.uv, 2));
    g.setAttribute('light', new THREE.Float32BufferAttribute(this.light, 2));
    g.setAttribute('ao', new THREE.Float32BufferAttribute(this.ao, 1));
    g.setAttribute('tint', new THREE.Float32BufferAttribute(this.tint, 3));
    g.setIndex(this.idx);
    g.computeBoundingSphere();
    return g;
  }
}

const kind = (b) => (b === B.AIR ? 0 : b === B.LEAVES || b === B.TORCH ? 2 : b === B.GLASS || b === B.WATER ? 3 : 1);

// tintFn(x, z) -> [r,g,b] multiplies the colour (used for the "show thread ownership" overlay)
export function buildChunk(E, cx, cz, tintFn) {
  const out = { opaque: new Buf(), cutout: new Buf(), trans: new Buf() };
  const x0 = cx * CH, z0 = cz * CH;
  const x1 = Math.min(E.sx, x0 + CH), z1 = Math.min(E.sz, z0 + CH);
  const opaqueAt = (x, y, z) => OPAQUE[E.get(x, y, z)];
  for (let x = x0; x < x1; ++x)
    for (let z = z0; z < z1; ++z) {
      const tint = tintFn ? tintFn(x, z) : [1, 1, 1];
      for (let y = 0; y < E.sy; ++y) {
        const b = E.get(x, y, z);
        if (b === B.AIR) continue;
        if (b === B.TORCH) { torch(E, out.cutout, x, y, z, tint); continue; }
        const k = kind(b);
        const buf = k === 1 ? out.opaque : k === 2 ? out.cutout : out.trans;
        const emissive = b === B.GLOWSTONE || b === B.LAVA;
        for (const f of FACES) {
          const nx = x + f.n[0], ny = y + f.n[1], nz = z + f.n[2];
          const nb = E.get(nx, ny, nz);
          if (OPAQUE[nb]) continue;
          if (k !== 1 && nb === b) continue;            // leaves/glass/water: hide shared faces
          if (k === 3 && nb !== B.AIR && nb !== B.TORCH && nb !== B.LEAVES) continue;
          quad(E, buf, x, y, z, f, FACE_TILES[b][f.slot], nx, ny, nz, emissive, opaqueAt, tint);
        }
      }
    }
  return { opaque: out.opaque.geometry(), cutout: out.cutout.geometry(), trans: out.trans.geometry() };
}

function quad(E, buf, x, y, z, f, tile, nx, ny, nz, emissive, opaqueAt, tint) {
  const [u0, v0, u1, v1] = tileUV(tile);
  // the two in-plane axes of this face
  const axis = f.n[0] ? 0 : f.n[1] ? 1 : 2;
  const ta = axis === 0 ? [1, 2] : axis === 1 ? [0, 2] : [0, 1];
  const aos = [];
  const base = buf.n;
  for (let i = 0; i < 4; ++i) {
    const c = f.c[i];
    buf.pos.push(x + c[0], y + c[1], z + c[2]);
    const q = QUAD_UV[i];
    buf.uv.push(q[0] ? u1 : u0, q[1] ? v1 : v0);
    if (emissive) {
      buf.light.push(-1, -1);
      buf.ao.push(f.shade);
      aos.push(3);
    } else {
      // smooth light: average the front cell and its 3 neighbours around this corner
      const s1 = [0, 0, 0], s2 = [0, 0, 0];
      s1[ta[0]] = c[ta[0]] ? 1 : -1;
      s2[ta[1]] = c[ta[1]] ? 1 : -1;
      const A = [nx + s1[0], ny + s1[1], nz + s1[2]];
      const Bc = [nx + s2[0], ny + s2[1], nz + s2[2]];
      const C = [nx + s1[0] + s2[0], ny + s1[1] + s2[1], nz + s1[2] + s2[2]];
      const oa = opaqueAt(...A), ob = opaqueAt(...Bc), oc = opaqueAt(...C);
      let [lb, ls] = E.light(nx, ny, nz);
      let cnt = 1;
      for (const [p, o] of [[A, oa], [Bc, ob], [C, oc && !(oa && ob)]]) {
        if (o) continue;
        const [b2, s2v] = E.light(p[0], p[1], p[2]);
        lb += b2; ls += s2v; ++cnt;
      }
      buf.light.push(lb / cnt / 15, ls / cnt / 15);
      const ao = oa && ob ? 0 : 3 - (oa + ob + oc);
      aos.push(ao);
      buf.ao.push(AO_CURVE[ao] * f.shade);
    }
    buf.tint.push(tint[0], tint[1], tint[2]);
  }
  buf.n += 4;
  // flip the diagonal so AO interpolates without the classic anisotropy artefact
  if (aos[0] + aos[2] < aos[1] + aos[3]) buf.idx.push(base + 1, base + 2, base + 3, base + 1, base + 3, base);
  else buf.idx.push(base, base + 1, base + 2, base, base + 2, base + 3);
}

function torch(E, buf, x, y, z, tint) {  // eslint-disable-line no-unused-vars
  const [u0, v0, u1, v1] = tileUV(FACE_TILES[B.TORCH][2]);
  const cx = x + 0.5, cz = z + 0.5, y0 = y, y1 = y + 0.75;
  // two crossed quads (cutout texture shows flame + stick)
  const quads = [
    [[cx - 0.5, y0, cz], [cx + 0.5, y0, cz], [cx + 0.5, y1 + 0.25, cz], [cx - 0.5, y1 + 0.25, cz]],
    [[cx, y0, cz - 0.5], [cx, y0, cz + 0.5], [cx, y1 + 0.25, cz + 0.5], [cx, y1 + 0.25, cz - 0.5]],
  ];
  for (const q of quads) {
    const base = buf.n;
    q.forEach((p, i) => {
      buf.pos.push(p[0], p[1], p[2]);
      const uv = QUAD_UV[i];
      buf.uv.push(uv[0] ? u1 : u0, uv[1] ? v1 : v0);
      buf.light.push(-1, -1);  // torches are drawn full-bright
      buf.ao.push(1);
      buf.tint.push(tint[0], tint[1], tint[2]);
    });
    buf.n += 4;
    buf.idx.push(base, base + 1, base + 2, base, base + 2, base + 3);
  }
}
