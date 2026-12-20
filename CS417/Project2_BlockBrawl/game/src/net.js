// Peer-to-peer networking over WebRTC data channels (PeerJS). The free PeerJS cloud
// server is only used to introduce the two browsers; game traffic goes peer to peer.
// The host's peer id is derived from the room code, so the guest only needs the code.
import Peer from 'peerjs';

const PREFIX = 'blockbrawl-v1-';
const ICE = { iceServers: [{ urls: 'stun:stun.l.google.com:19302' }, { urls: 'stun:global.stun.twilio.com:3478' }] };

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
  }
  on(ev, fn) { this.handlers[ev] = fn; return this; }
  emit(ev, ...a) { this.handlers[ev]?.(...a); }

  host(code) {
    this.isHost = true;
    this.code = code;
    this.peer = new Peer(PREFIX + code, { config: ICE, debug: 1 });
    this.peer.on('open', () => this.emit('ready', code));
    this.peer.on('connection', (conn) => {
      if (this.conn) { conn.on('open', () => { conn.send({ t: 'full' }); setTimeout(() => conn.close(), 200); }); return; }
      this.attach(conn);
    });
    this.peer.on('error', (e) => this.emit('error', e.type === 'unavailable-id' ? 'Room code already in use, try again.' : String(e.type || e)));
    this.peer.on('disconnected', () => this.peer && !this.peer.destroyed && this.peer.reconnect());
  }

  join(code, attempt = 0) {
    this.isHost = false;
    this.code = code;
    // the signalling socket occasionally never opens (e.g. tab started in the background):
    // retry with a fresh peer a few times
    clearTimeout(this.retry);
    this.retry = setTimeout(() => {
      if (this.peer && !this.peer.open && attempt < 3) { try { this.peer.destroy(); } catch { /* ignore */ } this.join(code, attempt + 1); }
    }, 6000);
    // pass our own random id so PeerJS does not need an extra HTTP request for one
    this.peer = new Peer(PREFIX + 'guest-' + Math.random().toString(36).slice(2, 10), { config: ICE, debug: 1 });
    this.peer.on('open', () => this.attach(this.peer.connect(PREFIX + code, { reliable: true })));
    this.peer.on('error', (e) => this.emit('error', e.type === 'peer-unavailable' ? `No room "${code}" found.` : String(e.type || e)));
  }

  attach(conn) {
    this.conn = conn;
    conn.on('open', () => this.emit('connected'));
    conn.on('data', (m) => this.emit('message', m));
    conn.on('close', () => { this.conn = null; this.emit('closed'); });
    conn.on('error', (e) => this.emit('error', String(e)));
  }

  send(m) { if (this.conn && this.conn.open) this.conn.send(m); }

  close() {
    clearTimeout(this.retry);
    try { this.conn?.close(); } catch { /* ignore */ }
    try { this.peer?.destroy(); } catch { /* ignore */ }
    this.conn = null; this.peer = null;
  }
}
