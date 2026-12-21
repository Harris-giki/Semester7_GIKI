// BlockBrawl: game flow, combat, world edits, networking glue and the engine HUD.
import '@fontsource/press-start-2p';
import './style.css';
import * as THREE from 'three';
import { loadEngine, B, BLOCK_NAMES } from './engine.js';
import { buildAtlas, iconFor } from './textures.js';
import { makeMaterials, CH } from './mesher.js';
import { WorldView } from './world_view.js';
import { Player, rayHitsPlayer, EYE } from './player.js';
import { Avatar } from './avatar.js';
import { Effects } from './effects.js';
import { Bot } from './bot.js';
import { Net, randomCode } from './net.js';

const WORLD = [96, 48, 96];
const WIN = 5;
const FUSE = 1.6;
const HOTBAR = [B.PLANKS, B.STONE, B.GLASS, B.TORCH, B.TNT, B.GLOWSTONE];
const THREAD_COLORS = ['#e74c3c', '#3498db', '#2ecc71', '#f1c40f', '#9b59b6', '#e67e22', '#1abc9c', '#ecf0f1'];

const $ = (id) => document.getElementById(id);
const show = (id, v = true) => $(id).classList.toggle('hidden', !v);

// ---------------------------------------------------------------- renderer
const renderer = new THREE.WebGLRenderer({ antialias: false, powerPreference: 'high-performance' });
renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
renderer.setSize(innerWidth, innerHeight);
$('stage').appendChild(renderer.domElement);
const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(75, innerWidth / innerHeight, 0.05, 400);
scene.add(camera);
addEventListener('resize', () => {
  camera.aspect = innerWidth / innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(innerWidth, innerHeight);
});

const atlas = buildAtlas();
const mats = makeMaterials(atlas.tex);
const effects = new Effects(scene);

// stars for the night sky
{
  const g = new THREE.BufferGeometry(), p = [];
  for (let i = 0; i < 900; ++i) {
    const u = Math.random() * 2 - 1, t = Math.random() * Math.PI * 2, r = 300;
    const s = Math.sqrt(1 - u * u);
    if (u < 0.05) continue;
    p.push(Math.cos(t) * s * r, u * r, Math.sin(t) * s * r);
  }
  g.setAttribute('position', new THREE.Float32BufferAttribute(p, 3));
  var stars = new THREE.Points(g, new THREE.PointsMaterial({ color: 0xffffff, size: 1.2, sizeAttenuation: false, transparent: true }));
  scene.add(stars);
}

// first-person sword
const viewSword = new THREE.Mesh(new THREE.BoxGeometry(0.05, 0.05, 0.6), new THREE.MeshBasicMaterial({ color: 0xcfd8dc }));
viewSword.position.set(0.32, -0.28, -0.55);
camera.add(viewSword);

// block highlight
const highlight = new THREE.LineSegments(new THREE.EdgesGeometry(new THREE.BoxGeometry(1.004, 1.004, 1.004)),
  new THREE.LineBasicMaterial({ color: 0x000000, transparent: true, opacity: 0.6 }));
scene.add(highlight);

// ---------------------------------------------------------------- state
let E = null;
const S = {
  phase: 'menu',          // menu | lobby | play | over
  mode: 'practice',       // practice | host | guest
  net: null,
  seed: 1,
  view: null,
  player: null,
  opp: null,              // Avatar
  oppT: { pos: new THREE.Vector3(), yaw: 0, pitch: 0, moving: false, dead: false },
  oppPos: new THREE.Vector3(),
  oppName: 'opponent',
  bot: null,
  botDead: 0,
  hp: 20, dead: 0, cool: 0, swing: 0,
  score: { me: 0, op: 0 },
  slot: 0,
  engineMode: 'cyclic', threads: 4, chunk: 16,
  owners: false,
  day: 0.15,
  pending: [],            // host: primed TNT {x,y,z,t,by}
  sendT: 0,
  locked: false,
  lastBlast: null,
};

// ---------------------------------------------------------------- engine boot
const badge = $('engine-badge');
loadEngine().then((eng) => {
  E = eng;
  S.threads = Math.max(1, Math.min(8, E.cores, 4));
  badge.innerHTML = E.threaded
    ? `engine ready · C++ → WebAssembly · <b>${E.cores}</b> logical cores · pthreads on Web Workers ✓`
    : 'engine ready · single-threaded fallback (page is not cross-origin isolated)';
  // invite link (?room=CODE): join straight away instead of leaving the friend on the menu,
  // where "Create match" would put both players in separate waiting lobbies
  const code = (new URLSearchParams(location.search).get('room') || '').trim().toUpperCase();
  if (code) {
    history.replaceState(null, '', location.pathname);
    $('join-code').value = code;
    $('btn-join').click();
  }
}).catch((e) => { badge.textContent = 'engine failed to load: ' + e; console.error(e); });

$('name').value = localStorage.getItem('bb-name') || `player${Math.floor(Math.random() * 900 + 100)}`;
const myName = () => ($('name').value.trim() || 'player').slice(0, 14);

// ---------------------------------------------------------------- menu actions
$('btn-practice').onclick = () => {
  if (!E) return;
  localStorage.setItem('bb-name', myName());
  S.mode = 'practice';
  S.oppName = 'training bot';
  startMatch((Math.random() * 1e9) >>> 0);
};

$('btn-host').onclick = () => {
  if (!E) return;
  localStorage.setItem('bb-name', myName());
  const code = randomCode();
  S.mode = 'host';
  S.net?.close();
  S.net = new Net();
  wireNet(S.net);
  S.net.host(code);
  $('lobby-code').textContent = code;
  $('lobby-status').textContent = 'Connecting to the matchmaking server…';
  show('menu', false); show('lobby');
  S.phase = 'lobby';
};

$('btn-join').onclick = () => {
  if (!E) return;
  const code = $('join-code').value.trim().toUpperCase();
  if (code.length !== 5) { $('menu-status').textContent = 'Enter the 5-letter room code.'; return; }
  localStorage.setItem('bb-name', myName());
  S.mode = 'guest';
  S.net?.close();
  S.net = new Net();
  wireNet(S.net);
  S.net.join(code);
  $('menu-status').textContent = `Joining ${code}…`;
  $('btn-join').disabled = true;
  setTimeout(() => { $('btn-join').disabled = false; }, 4000);
};

$('btn-copy').onclick = async () => {
  const url = `${location.origin}${location.pathname}?room=${$('lobby-code').textContent}`;
  try { await navigator.clipboard.writeText(url); $('lobby-status').textContent = 'Link copied. Waiting for your opponent…'; }
  catch { $('lobby-status').textContent = url; }
};
$('btn-cancel').onclick = () => toMenu();
$('btn-help').onclick = () => show('help');
$('btn-help-close').onclick = () => show('help', false);
$('btn-lab').onclick = () => openLab();
$('btn-lab-close').onclick = () => { show('lab', false); if (S.phase === 'play') lockPointer(); };
$('btn-lab-run').onclick = () => runLab();
$('btn-resume').onclick = () => lockPointer();
$('btn-leave').onclick = () => toMenu();
$('btn-menu').onclick = () => toMenu();
$('btn-rematch').onclick = () => {
  if (S.mode === 'guest') { S.net.send({ t: 'rematch-req' }); $('over-sub').textContent = 'Asked the host for a rematch…'; return; }
  const seed = (Math.random() * 1e9) >>> 0;
  if (S.mode === 'host') S.net.send({ t: 'welcome', seed, name: myName() });
  startMatch(seed);
};

// ---------------------------------------------------------------- networking
function wireNet(net) {
  const status = (msg) => { $(net.isHost ? 'lobby-status' : 'menu-status').textContent = msg; };
  net.on('ready', () => { $('lobby-status').textContent = 'Waiting for your opponent to join…'; })
    .on('status', (msg) => { if (S.net === net) status(msg); })
    .on('open-timeout', () => {
      if (S.net === net && S.phase === 'lobby') $('lobby-status').textContent =
        'A player tried to join, but a direct connection could not be opened (one of the networks blocks '
        + 'peer-to-peer). Still waiting: they can press Join again, or try the same Wi-Fi or a phone hotspot.';
    })
    .on('connected', () => {
      if (net.isHost) $('lobby-status').textContent = 'Opponent connected!';
      else net.send({ t: 'hello', name: myName() });
    })
    .on('message', onMessage)
    .on('closed', () => {
      if (S.net !== net) return;
      if (S.phase === 'play' || S.phase === 'over') { feed('Opponent left the match.'); setTimeout(toMenu, 1800); }
      else if (net.isHost && S.phase === 'lobby') $('lobby-status').textContent = 'Waiting for your opponent to join…';
    })
    .on('error', (msg) => {
      if (S.net !== net) return;
      $('menu-status').textContent = msg;
      $('lobby-status').textContent = msg;
      $('btn-join').disabled = false;
    });
}

function onMessage(m) {
  switch (m.t) {
    case 'hello': {                       // host <- guest
      S.oppName = m.name || 'guest';
      S.seed = (Math.random() * 1e9) >>> 0;
      S.net.send({ t: 'welcome', seed: S.seed, name: myName() });
      startMatch(S.seed);
      break;
    }
    case 'welcome':                       // guest <- host (also used for rematch)
      S.oppName = m.name || 'host';
      startMatch(m.seed);
      break;
    case 'full': $('menu-status').textContent = 'That room is full.'; break;
    case 's':                             // opponent state, 20 Hz
      S.oppT.pos.set(m.p[0], m.p[1], m.p[2]);
      S.oppT.yaw = m.y; S.oppT.pitch = m.x; S.oppT.moving = m.mv; S.oppT.dead = m.d;
      if (m.sw && S.opp) S.opp.swing = 1;
      break;
    case 'req':                           // host <- guest: please edit
      if (S.mode === 'host' && validEdit(m.x, m.y, m.z, m.b, true)) commitEdit(m.x, m.y, m.z, m.b);
      break;
    case 'edit': applyEdit(m.x, m.y, m.z, m.b); break;
    case 'req-prime': if (S.mode === 'host') primeTNT(m.x, m.y, m.z, 'op'); break;
    case 'prime': effects.prime(m.x, m.y, m.z, FUSE); break;
    case 'boom': detonate(m.x, m.y, m.z, m.by === 'host' ? 'op' : 'me'); break;
    case 'hit': takeDamage(m.dmg, m.kx, m.kz, 'op'); break;
    case 'died':
      S.score.me++;
      feed(`You knocked out ${S.oppName}!`);
      checkWin();
      break;
    case 'rematch-req':
      if (S.mode === 'host') $('btn-rematch').click();
      break;
  }
}

// ---------------------------------------------------------------- match lifecycle
function startMatch(seed) {
  S.seed = seed;
  E.init(WORLD[0], WORLD[1], WORLD[2], seed);
  relight(false);
  S.view?.dispose();
  S.view = new WorldView(scene, E, mats);
  S.view.tintFn = S.owners ? ownerTint : null;
  S.view.buildAll();
  effects.clear();
  S.player = new Player(camera, E);
  S.opp?.dispose();
  S.opp = new Avatar(scene, S.mode === 'host' || S.mode === 'practice'
    ? { shirt: '#3f7fd8', band: '#ecf0f1', name: S.oppName }
    : { shirt: '#c0392b', band: '#f1c40f', name: S.oppName });
  S.bot = S.mode === 'practice' ? new Bot(E) : null;
  S.score = { me: 0, op: 0 };
  S.pending = [];
  S.hp = 20; S.dead = 0;
  spawn(S.player, S.mode === 'guest' ? 1 : 0);
  if (S.bot) spawn(S.bot.body, 1);
  S.phase = 'play';
  for (const id of ['menu', 'lobby', 'over', 'dead']) show(id, false);
  show('hud');
  buildHotbar();
  updateHUD();
  feed(`Arena seed ${seed}. Light comes from the C++ engine: ${E.stats.ms.toFixed(2)} ms for ${(E.px * E.py * E.pz / 1e6).toFixed(2)}M cells.`);
  lockPointer();
}

function spawnPoints() {
  const [sx, , sz] = WORLD;
  return [[14, 14], [sx - 15, sz - 15], [14, sz - 15], [sx - 15, 14], [sx >> 1, 10], [sx >> 1, sz - 11]];
}
function spawn(body, which) {
  const pts = spawnPoints();
  let [x, z] = pts[which % pts.length];
  if (which >= 2) {  // respawn: pick the point farthest from the opponent
    const o = S.bot && body === S.bot.body ? S.player.pos : S.bot ? S.bot.pos : S.oppPos;
    let best = -1;
    for (const [px, pz] of pts) { const d = Math.hypot(px - o.x, pz - o.z); if (d > best) { best = d; [x, z] = [px, pz]; } }
  }
  body.pos.set(x + 0.5, E.top(x, z) + 1.01, z + 0.5);
  body.vel.set(0, 0, 0);
  body.yaw = Math.atan2(-(WORLD[0] / 2 - x), -(WORLD[2] / 2 - z));
}

function toMenu() {
  S.net?.close();
  S.net = null;
  S.phase = 'menu';
  document.exitPointerLock?.();
  for (const id of ['hud', 'lobby', 'pause', 'dead', 'over', 'lab']) show(id, false);
  show('menu');
  $('menu-status').textContent = '';
}

function checkWin() {
  if (S.score.me < WIN && S.score.op < WIN) { updateHUD(); return; }
  S.phase = 'over';
  updateHUD();
  document.exitPointerLock?.();
  const won = S.score.me >= WIN;
  $('over-title').textContent = won ? 'Victory!' : 'Defeat';
  $('over-sub').textContent = `${myName()} ${S.score.me} : ${S.score.op} ${S.oppName}`;
  show('over');
}

// ---------------------------------------------------------------- world edits (host orders them)
function validEdit(x, y, z, b, fromGuest) {
  if (!E.inside(x, y, z)) return false;
  const cur = E.get(x, y, z);
  if (cur === B.BEDROCK) return false;
  if (b !== B.AIR) {
    if (cur !== B.AIR && cur !== B.WATER) return false;
    if (b !== B.TORCH && (S.player.overlaps(x, y, z) || S.player.overlaps(x, y, z, S.oppPos) ||
      (S.bot && S.player.overlaps(x, y, z, S.bot.pos)))) return false;
  }
  void fromGuest;
  return true;
}

function requestEdit(x, y, z, b) {
  if (!validEdit(x, y, z, b, false)) return;
  if (S.mode === 'guest') S.net.send({ t: 'req', x, y, z, b });
  else commitEdit(x, y, z, b);
}
function commitEdit(x, y, z, b) {   // host / practice
  applyEdit(x, y, z, b);
  if (S.mode === 'host') S.net.send({ t: 'edit', x, y, z, b });
}
function applyEdit(x, y, z, b) {
  if (!E.set(x, y, z, b)) return;
  relight(true);
  S.view.rebuildAround([[x, y, z]]);
}

function relight(log) {
  const st = E.relight(S.engineMode, S.threads, S.chunk);
  if (log) updateEnginePanel();
  return st;
}

// ---------------------------------------------------------------- TNT
function primeTNT(x, y, z, by) {    // host / practice decides the fuse
  if (E.get(x, y, z) !== B.TNT || S.pending.some((p) => p.x === x && p.y === y && p.z === z)) return;
  S.pending.push({ x, y, z, t: FUSE, by });
  effects.prime(x, y, z, FUSE);
  if (S.mode === 'host') S.net.send({ t: 'prime', x, y, z });
}

function detonate(x, y, z, by) {
  effects.unprime(x, y, z);
  if (E.get(x, y, z) !== B.TNT) return;  // already destroyed by an earlier chain
  const res = E.explode(x, y, z);
  for (const [a, b, c] of res.list) effects.unprime(a, b, c);
  S.pending = S.pending.filter((p) => E.get(p.x, p.y, p.z) === B.TNT);
  const st = relight(false);
  const chunks = S.view.rebuildAround(res.list.length ? res.list : [[x, y, z]]);
  S.lastBlast = { n: res.list.length, waves: res.waves, ms: res.ms, relight: st.ms, chunks };
  updateEnginePanel();
  effects.debris(res.list, ([a, b, c]) => (b < 4 ? 0x555555 : ((a + c) & 1 ? 0x8b5a2b : 0x6b8e23)));
  const centre = new THREE.Vector3(x + 0.5, y + 0.5, z + 0.5);
  const R = 4.5 + 1.5 * Math.cbrt(Math.max(1, res.list.length) / 10);
  effects.boom(res.list.length / 40);
  if (S.player.pos.distanceTo(centre) < 40) $('flash').style.opacity = String(Math.max(0, 0.7 - S.player.pos.distanceTo(centre) / 40));
  feed(`TNT: ${res.list.length} blocks, ${res.waves} wave(s), blast ${res.ms.toFixed(2)} ms + relight ${st.ms.toFixed(2)} ms`);
  // damage: each client is responsible for its own health (and the bot's in practice)
  const hurt = (pos) => {
    const d = pos.clone().add(new THREE.Vector3(0, 0.9, 0)).distanceTo(centre);
    if (d >= R) return null;
    const dir = pos.clone().sub(centre).setY(0).normalize();
    return { dmg: Math.round(18 * (1 - d / R)), kx: dir.x * 9, kz: dir.z * 9 };
  };
  if (S.dead <= 0) { const h = hurt(S.player.pos); if (h) takeDamage(h.dmg, h.kx, h.kz, by); }
  if (S.bot && S.botDead <= 0) { const h = hurt(S.bot.pos); if (h) damageBot(h.dmg, h.kx, h.kz); }
}

// ---------------------------------------------------------------- combat
function attack() {
  if (S.cool > 0 || S.dead > 0) return;
  S.cool = 0.4;
  S.swing = 1;
  const o = camera.position, d = S.player.forward();
  const hit = S.player.raycast(5);
  const target = S.bot ? (S.botDead > 0 ? null : S.bot.pos) : (S.oppT.dead ? null : S.oppPos);
  const td = target ? rayHitsPlayer(o, d, target) : Infinity;
  if (td < 3.6 && (!hit || td < hit.dist)) {
    const kx = d.x * 7, kz = d.z * 7;
    if (S.bot) damageBot(4, kx, kz);
    else { S.net.send({ t: 'hit', dmg: 4, kx, kz }); S.opp.hurt = 1; }
    return;
  }
  if (!hit) return;
  if (hit.b === B.TNT) {
    if (S.mode === 'guest') S.net.send({ t: 'req-prime', x: hit.x, y: hit.y, z: hit.z });
    else primeTNT(hit.x, hit.y, hit.z, 'me');
    return;
  }
  requestEdit(hit.x, hit.y, hit.z, B.AIR);
}

function place() {
  if (S.dead > 0) return;
  const hit = S.player.raycast(6);
  if (!hit) return;
  S.swing = 0.6;
  requestEdit(hit.x + hit.nx, hit.y + hit.ny, hit.z + hit.nz, HOTBAR[S.slot]);
}

function takeDamage(dmg, kx, kz, by) {
  if (S.dead > 0 || S.phase !== 'play') return;
  S.hp -= dmg;
  S.player.vel.x += kx; S.player.vel.z += kz; S.player.vel.y = Math.max(S.player.vel.y, 5);
  $('vignette').style.boxShadow = 'inset 0 0 160px rgba(200,0,0,0.7)';
  setTimeout(() => { $('vignette').style.boxShadow = ''; }, 220);
  if (S.hp <= 0) {
    S.hp = 0;
    S.dead = 3;
    S.score.op++;
    if (S.mode !== 'practice') S.net.send({ t: 'died' });
    $('dead-title').textContent = by === 'me' ? 'You blew yourself up' : `${S.oppName} knocked you out`;
    show('dead');
    feed(`${S.oppName} scores.`);
    checkWin();
  }
  updateHUD();
}

function damageBot(dmg, kx, kz) {
  S.bot.hp -= dmg;
  S.bot.body.vel.x += kx; S.bot.body.vel.z += kz; S.bot.body.vel.y = 5;
  S.opp.hurt = 1;
  if (S.bot.hp <= 0) {
    S.botDead = 2;
    S.score.me++;
    feed('Training bot knocked out!');
    checkWin();
  }
}

// ---------------------------------------------------------------- input
function lockPointer() {
  show('pause', false);
  renderer.domElement.requestPointerLock?.();
}
renderer.domElement.addEventListener('click', () => { if (S.phase === 'play' && !S.locked) lockPointer(); });
document.addEventListener('pointerlockchange', () => {
  S.locked = document.pointerLockElement === renderer.domElement;
  if (!S.locked && S.phase === 'play' && $('lab').classList.contains('hidden')) show('pause');
  if (S.locked) show('pause', false);
});
document.addEventListener('mousemove', (e) => { if (S.locked && S.player) S.player.look(e.movementX, e.movementY); });
document.addEventListener('mousedown', (e) => {
  if (!S.locked || S.phase !== 'play') return;
  if (e.button === 0) attack();
  if (e.button === 2) place();
});
document.addEventListener('contextmenu', (e) => e.preventDefault());
document.addEventListener('wheel', (e) => {
  if (!S.locked) return;
  S.slot = (S.slot + (e.deltaY > 0 ? 1 : HOTBAR.length - 1)) % HOTBAR.length;
  buildHotbar();
});
document.addEventListener('keydown', (e) => {
  if (document.activeElement?.tagName === 'INPUT') return;
  if (S.player) S.player.keys.add(e.code);
  if (S.phase !== 'play') return;
  if (e.code.startsWith('Digit')) { const n = +e.code.slice(5) - 1; if (n >= 0 && n < HOTBAR.length) { S.slot = n; buildHotbar(); } }
  if (e.code === 'KeyM') {
    const modes = E.threaded ? ['serial', 'cyclic', 'slab'] : ['serial'];
    S.engineMode = modes[(modes.indexOf(S.engineMode) + 1) % modes.length];
    afterEngineChange();
  }
  if (e.code === 'BracketRight') { S.threads = Math.min(8, Math.max(1, E.cores), S.threads + 1); afterEngineChange(); }
  if (e.code === 'BracketLeft') { S.threads = Math.max(1, S.threads - 1); afterEngineChange(); }
  if (e.code === 'KeyO') { S.owners = !S.owners; S.view.tintFn = S.owners ? ownerTint : null; S.view.buildAll(); updateEnginePanel(); }
  if (e.code === 'KeyN') { const d = [0.15, 0.55, 1.0]; S.day = d[(d.indexOf(S.day) + 1) % d.length]; }
  if (e.code === 'KeyB') { document.exitPointerLock?.(); openLab(); }
});
document.addEventListener('keyup', (e) => S.player?.keys.delete(e.code));

function afterEngineChange() {
  relight(true);
  if (S.owners) S.view.buildAll();
  feed(`Engine: ${E.stats.mode}, relight ${E.stats.ms.toFixed(2)} ms`);
}

// colour terrain by the thread that owns its chunk (same formula as light_pthreads.cpp)
function ownerTint(x, z) {
  if (S.engineMode === 'serial') return [1, 1, 1];
  const C = S.chunk, T = S.threads;
  const ncx = Math.ceil(E.sx / C), ncz = Math.ceil(E.sz / C), nc = ncx * ncz;
  const id = Math.floor(x / C) * ncz + Math.floor(z / C);
  const own = S.engineMode === 'slab' ? Math.floor(id * T / nc) : id % T;
  const c = new THREE.Color(THREAD_COLORS[own % THREAD_COLORS.length]);
  return [0.2 + c.r * 1.25, 0.2 + c.g * 1.25, 0.2 + c.b * 1.25];
}

// ---------------------------------------------------------------- HUD
function buildHotbar() {
  $('hotbar').innerHTML = HOTBAR.map((b, i) =>
    `<div class="slot ${i === S.slot ? 'sel' : ''}"><span>${i + 1}</span><img src="${iconFor(atlas.canvas, b)}" title="${BLOCK_NAMES[b]}"></div>`).join('');
}

function updateHUD() {
  const hearts = [];
  for (let i = 0; i < 10; ++i) {
    const v = S.hp - i * 2;
    hearts.push(`<div class="heart ${v >= 2 ? 'full' : v === 1 ? 'half' : ''}"></div>`);
  }
  $('hearts').innerHTML = hearts.join('');
  $('score').innerHTML = `<span class="me">${esc(myName())} ${S.score.me}</span> : <span class="op">${S.score.op} ${esc(S.oppName)}</span> · first to ${WIN}`;
  updateEnginePanel();
}

function updateEnginePanel() {
  if (!E || !E.stats) return;
  const s = E.stats;
  const b = S.lastBlast;
  const legend = S.owners && S.engineMode !== 'serial'
    ? `<div class="legend">${Array.from({ length: S.threads }, (_, i) => `<span><i style="background:${THREAD_COLORS[i % 8]}"></i> T${i}</span>`).join(' ')}</div>` : '';
  $('engine-panel').innerHTML = `
    <div class="t">WORLD ENGINE · C++ → WASM</div>
    mode <b>${s.mode}</b><br>
    relight <b class="hot">${s.ms.toFixed(2)} ms</b> (setup ${s.setup.toFixed(2)} · flood ${s.prop.toFixed(2)})<br>
    cells ${(E.px * E.py * E.pz / 1e6).toFixed(2)}M · expanded ${Math.round(s.expanded).toLocaleString()}<br>
    ${s.mode === 'serial' ? 'no messages (one thread)' : `messages ${Math.round(s.messages).toLocaleString()} · rounds ${s.rounds}`}<br>
    ${b ? `last blast <b>${b.n}</b> blocks · ${b.waves} waves · ${b.ms.toFixed(1)} ms` : 'no explosions yet'}<br>
    <span style="opacity:.75">M mode · [ ] threads · O owners · N night · B lab</span>${legend}`;
}

function feed(text) {
  const d = document.createElement('div');
  d.textContent = text;
  $('feed').appendChild(d);
  while ($('feed').children.length > 6) $('feed').firstChild.remove();
  setTimeout(() => d.remove(), 7000);
}
const esc = (s) => s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));

// ---------------------------------------------------------------- Parallel Lab
function openLab() {
  if (!E) return;
  show('lab');
  if (!E.threaded) $('lab-out').innerHTML = '<p class="bad">This page is not cross-origin isolated, so WebAssembly threads are unavailable here. Only the serial engine can run.</p>';
}

async function runLab() {
  const btn = $('btn-lab-run');
  btn.disabled = true;
  const out = $('lab-out');
  const [sx, sy, sz] = $('lab-size').value.split('x').map(Number);
  const chunk = +$('lab-chunk').value;
  const tick = () => new Promise((r) => setTimeout(r, 0));
  out.innerHTML = `generating ${sx}×${sy}×${sz} world…`;
  await tick();
  const gen = E.benchWorld(sx, sy, sz, 1);
  const reps = 5;
  const median = (a) => { const s = [...a].sort((p, q) => p - q); return s[s.length >> 1]; };
  const time = async (mode, t) => {
    E.benchRun(mode, t, chunk);  // warm-up
    const v = [];
    for (let i = 0; i < reps; ++i) { v.push(E.benchRun(mode, t, chunk)); await tick(); }
    return median(v);
  };
  const rows = [];
  const render = () => {
    const serial = rows[0]?.ms || 1;
    const maxMs = Math.max(...rows.map((r) => r.ms));
    out.innerHTML = `<div class="small">world generated in ${gen.toFixed(0)} ms · median of ${reps} runs after 1 warm-up · chunk ${chunk}</div>` +
      rows.map((r) => `<div class="bar-row"><span>${r.label}</span><div class="bar ${r.serial ? 'serial' : ''}" style="width:${(r.ms / maxMs * 100).toFixed(1)}%"></div>
        <span>${r.ms.toFixed(2)} ms · <b>${(serial / r.ms).toFixed(2)}×</b></span></div>`).join('');
  };
  rows.push({ label: 'serial reference', ms: await time(0, 1), serial: true });
  render();
  const ts = [1, 2, 4, 8].filter((t) => E.threaded && t <= Math.max(1, E.cores));
  for (const t of ts) { rows.push({ label: `pthreads ×${t} (cyclic)`, ms: await time(1, t) }); render(); }
  if (E.threaded && ts.length) {
    const tmax = ts[ts.length - 1];
    rows.push({ label: `pthreads ×${tmax} (slab)`, ms: await time(2, tmax) });
    render();
    const ok = E.benchVerify(tmax, chunk);
    out.innerHTML += `<p class="${ok ? 'ok' : 'bad'}">${ok ? '✓ parallel light arrays are byte-identical to the serial ones' : '✗ mismatch!'}</p>`;
  }
  btn.disabled = false;
}

// ---------------------------------------------------------------- main loop
const clock = new THREE.Clock();
const tmpV = new THREE.Vector3();
function frame() {
  requestAnimationFrame(frame);
  const dt = Math.min(0.05, clock.getDelta());
  if (S.phase === 'play' || S.phase === 'over') step(dt);
  const day = S.day;
  const sky = new THREE.Color(0x0b1026).lerp(new THREE.Color(0x8fbaf0), day);
  scene.background = sky;
  mats.opaque.uniforms.day.value = day;
  mats.opaque.uniforms.fogColor.value.copy(sky);
  stars.material.opacity = Math.max(0, 1 - day * 1.6);
  $('flash').style.opacity = String(Math.max(0, (+$('flash').style.opacity || 0) - dt * 1.5));
  renderer.render(scene, camera);
}

function lightAt(p) {
  const [b, s] = E.light(Math.floor(p.x), Math.floor(p.y + 1), Math.floor(p.z));
  const c = (l) => Math.pow(0.8, 15 - l);
  return Math.max(c(b), c(s) * (0.32 + 0.68 * S.day));
}

function step(dt) {
  const P = S.player;
  // host: tick TNT fuses
  if (S.mode !== 'guest') {
    for (const p of [...S.pending]) {
      p.t -= dt;
      if (p.t <= 0) {
        S.pending.splice(S.pending.indexOf(p), 1);
        if (S.mode === 'host') S.net.send({ t: 'boom', x: p.x, y: p.y, z: p.z, by: p.by === 'me' ? 'host' : 'guest' });
        detonate(p.x, p.y, p.z, p.by);
      }
    }
  }
  if (S.dead > 0) {
    S.dead -= dt;
    $('dead-sub').textContent = `Respawning in ${Math.ceil(S.dead)}…`;
    if (S.dead <= 0 && S.phase === 'play') { S.dead = 0; S.hp = 20; spawn(P, 2); show('dead', false); updateHUD(); }
  }
  P.update(dt, S.dead > 0 || !S.locked);
  if (S.dead > 0) camera.position.y -= 0.6;
  S.cool -= dt;
  S.swing = Math.max(0, S.swing - dt * 4);
  viewSword.rotation.x = -Math.sin(S.swing * Math.PI) * 1.1;
  viewSword.visible = S.dead <= 0;

  // opponent
  if (S.bot) {
    if (S.botDead > 0) {
      S.botDead -= dt;
      if (S.botDead <= 0) { S.botDead = 0; S.bot.hp = 20; spawn(S.bot.body, 2); }
    }
    const dmg = S.bot.update(dt, P.pos, S.botDead <= 0 && S.dead <= 0 && S.phase === 'play');
    if (dmg) {
      S.opp.swing = 1;
      const dir = tmpV.copy(P.pos).sub(S.bot.pos).setY(0).normalize();
      takeDamage(dmg, dir.x * 6, dir.z * 6, 'op');
    }
    S.oppPos.copy(S.bot.pos);
    S.opp.setVisible(S.botDead <= 0);
    S.opp.pose(S.bot.pos, S.bot.body.yaw, 0, S.bot.body.walkPhase, S.bot.moving, lightAt(S.bot.pos), dt);
  } else {
    S.oppPos.lerp(S.oppT.pos, Math.min(1, dt * 12));
    S.opp.setVisible(!S.oppT.dead);
    S.opp.pose(S.oppPos, S.oppT.yaw, S.oppT.pitch, performance.now() / 300, S.oppT.moving, lightAt(S.oppPos), dt);
    S.sendT -= dt;
    if (S.sendT <= 0 && S.net) {
      S.sendT = 0.05;
      S.net.send({ t: 's', p: [+P.pos.x.toFixed(3), +P.pos.y.toFixed(3), +P.pos.z.toFixed(3)], y: +P.yaw.toFixed(3),
        x: +P.pitch.toFixed(3), mv: Math.hypot(P.vel.x, P.vel.z) > 0.5, sw: S.swing > 0.9, d: S.dead > 0 });
    }
  }

  // block highlight
  const hit = S.locked && S.dead <= 0 ? P.raycast(6) : null;
  highlight.visible = !!hit;
  if (hit) highlight.position.set(hit.x + 0.5, hit.y + 0.5, hit.z + 0.5);
  effects.update(dt, camera);
  void EYE; void CH;
}

frame();

// dev-only handle for automated testing in the browser console
if (import.meta.env.DEV) window.__bb = { S, get E() { return E; }, primeTNT, detonate, requestEdit, attack, place, takeDamage, damageBot, runLab, B };
