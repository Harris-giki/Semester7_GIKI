// Peer-to-peer networking over WebRTC data channels (PeerJS). The free PeerJS cloud
// server is only used to introduce the two browsers; game traffic goes peer to peer.
// The host's peer id is derived from the room code, so the guest only needs the code.
//
// Robustness rules (each one fixes a way a lobby used to get stuck):
// - the host only refuses a newcomer if it already has an OPEN connection; a half-open
//   attempt that never finished is dropped and replaced;
// - a data channel that does not open within OPEN_TIMEOUT is closed (host goes back to
//   waiting, guest retries with a fresh peer, up to MAX_TRIES);
// - lost connections to the matchmaking server are retried, and every failure ends in
//   a readable message instead of a bare PeerJS error code.
import Peer from 'peerjs';

const PREFIX = 'blockbrawl-v1-';
const ICE = {
  iceServers: [
    { urls: ['stun:stun.l.google.com:19302', 'stun:stun1.l.google.com:19302'] },
    { urls: 'stun:global.stun.twilio.com:3478' },
  ],
};
const OPEN_TIMEOUT = 12000;   // ms for the direct connection to open once the room is found
const SERVER_TIMEOUT = 8000;  // ms to reach the matchmaking server
const MAX_TRIES = 4;

const SERVER_ERRORS = new Set(['network', 'server-error', 'socket-error', 'socket-closed', 'disconnected']);

export const NET_MESSAGES = {
  server: "Can't reach the matchmaking server. Check your internet connection and try again.",
  p2p: 'Found the room, but a direct connection to the other player could not be opened. '
     + 'One of the two networks blocks peer-to-peer (common on university Wi-Fi and some mobile data). '
     + 'Try again, or put both players on the same Wi-Fi or a phone hotspot.',
  noroom: (code) => `No room "${code}" found. Check the code, and that the host is still on the waiting screen.`,
  taken: 'That room code is already in use. Go back and create a new match.',
};

export function randomCode() {
  const a = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';
  let s = '';
  for (let i = 0; i < 5; ++i) s += a[Math.floor(Math.random() * a.length)];
  return s;
}

export class Net {
  constructor() {
    this.peer = null;
    this.conn = null;
    this.handlers = {};
    this.isHost = false;
    this.closed = false;
  }
  on(ev, fn) { this.handlers[ev] = fn; return this; }
  emit(ev, ...a) { this.handlers[ev]?.(...a); }

  // ------------------------------------------------------------------ host
  host(code) {
    this.isHost = true;
    this.code = code;
    const peer = this.peer = new Peer(PREFIX + code, { config: ICE, debug: 1 });
    peer.on('open', () => this.emit('ready', code));
    peer.on('connection', (conn) => {
      if (this.conn && this.conn.open) {   // a real match is already connected
        conn.on('open', () => { conn.send({ t: 'full' }); setTimeout(() => conn.close(), 200); });
        return;
      }
      if (this.conn) { const old = this.conn; this.conn = null; try { old.close(); } catch { /* ignore */ } }
      this.emit('status', 'A player found your room, connecting…');
      this.attach(conn);
    });
    peer.on('error', (e) => {
      const t = e?.type || String(e);
      if (t === 'unavailable-id') this.emit('error', NET_MESSAGES.taken);
      else if (SERVER_ERRORS.has(t)) this.emit('status', 'Lost the matchmaking server, reconnecting…');
      else this.emit('status', `Network problem (${t}), still waiting…`);
    });
    // keep the room registered while waiting; during a match this does not matter
    peer.on('disconnected', () => {
      if (this.closed || peer.destroyed) return;
      setTimeout(() => { if (!this.closed && !peer.destroyed && peer.disconnected) peer.reconnect(); }, 1000);
    });
  }

  // ------------------------------------------------------------------ guest
  join(code) {
    this.isHost = false;
    this.code = code;
    this.tries = 0;
    this.reachedHost = false;   // did any attempt get as far as finding the room?
    this.tryJoin();
  }

  tryJoin() {
    if (this.closed) return;
    const code = this.code;
    this.tries += 1;
    clearTimeout(this.retry);
    clearTimeout(this.openTimer);
    if (this.peer) { const old = this.peer; this.peer = null; try { old.destroy(); } catch { /* ignore */ } }
    this.conn = null;
    this.emit('status', this.tries === 1 ? `Joining ${code}: contacting the matchmaking server…`
                                         : `Joining ${code}: retrying (attempt ${this.tries})…`);
    // pass our own random id so PeerJS does not need an extra HTTP request for one
    const peer = this.peer = new Peer(PREFIX + 'guest-' + Math.random().toString(36).slice(2, 10), { config: ICE, debug: 1 });
    this.retry = setTimeout(() => { if (this.peer === peer && !peer.open) this.fail('server'); }, SERVER_TIMEOUT);
    peer.on('open', () => {
      if (this.peer !== peer) return;
      clearTimeout(this.retry);
      this.reachedHost = true;
      this.emit('status', `Joining ${code}: connecting to the host…`);
      this.attach(peer.connect(PREFIX + code, { reliable: true }));
    });
    peer.on('error', (e) => {
      if (this.peer !== peer || (this.conn && this.conn.open)) return;
      const t = e?.type || String(e);
      if (t === 'peer-unavailable') this.fail('noroom');
      else if (SERVER_ERRORS.has(t)) this.fail('server');
      else this.fail('p2p');
    });
  }

  fail(kind) {
    if (this.closed || (this.conn && this.conn.open)) return;
    clearTimeout(this.retry);
    clearTimeout(this.openTimer);
    // a missing room is retried once (the host may be reconnecting), the rest up to MAX_TRIES
    // (server hiccups are cheap to retry; a blocked direct connection costs OPEN_TIMEOUT per try)
    const limit = kind === 'noroom' ? 2 : kind === 'server' ? MAX_TRIES + 2 : MAX_TRIES;
    if (this.tries < limit) { this.retry = setTimeout(() => this.tryJoin(), Math.min(3000, 700 * 2 ** (this.tries - 1))); return; }
    if (this.peer) { const old = this.peer; this.peer = null; try { old.destroy(); } catch { /* ignore */ } }
    this.conn = null;
    // report the most telling failure: if the room was found once, the real problem is the direct connection
    if (kind === 'server' && this.reachedHost) kind = 'p2p';
    this.emit('error', kind === 'noroom' ? NET_MESSAGES.noroom(this.code) : NET_MESSAGES[kind]);
  }

  // ------------------------------------------------------------------ both
  attach(conn) {
    this.conn = conn;
    let opened = false;
    clearTimeout(this.openTimer);
    this.openTimer = setTimeout(() => {
      if (this.conn !== conn || opened) return;
      this.conn = null;
      try { conn.close(); } catch { /* ignore */ }
      if (this.isHost) this.emit('open-timeout');
      else this.fail('p2p');
    }, OPEN_TIMEOUT);
    conn.on('open', () => {
      if (this.conn !== conn) return;
      opened = true;
      clearTimeout(this.openTimer);
      this.emit('connected');
    });
    conn.on('data', (m) => { if (this.conn === conn) this.emit('message', m); });
    conn.on('close', () => {
      if (this.conn !== conn) return;
      this.conn = null;
      clearTimeout(this.openTimer);
      if (!this.isHost && !opened) this.fail('p2p');
      else this.emit('closed', opened);
    });
    conn.on('error', () => { /* followed by close or by the open timeout */ });
  }

  send(m) { if (this.conn && this.conn.open) this.conn.send(m); }

  close() {
    this.closed = true;
    clearTimeout(this.retry);
    clearTimeout(this.openTimer);
    try { this.conn?.close(); } catch { /* ignore */ }
    try { this.peer?.destroy(); } catch { /* ignore */ }
    this.conn = null; this.peer = null;
  }
}
