// Design B: POSIX threads, owner-computes column chunks, bulk-synchronous messages.
//
// The x-z plane is cut into C x C column chunks (full height). Each chunk has exactly one
// owner thread, and only the owner reads or writes the light of its cells, so the light
// array needs no atomics. Each thread runs the serial bucket algorithm on its own cells;
// a relaxation that crosses into another owner's chunk becomes a message (cell, value)
// in an outbox for that owner. Rounds:
//
//   local Dial 15..2 -> publish outboxes into mail[src][dst] -> BARRIER
//   -> apply incoming (raise + push) -> sum everyone's sent count -> BARRIER
//   -> stop when nobody sent anything this round
//
// This is label-correcting: a message may raise a cell that was already expanded in an
// earlier round, so it is expanded again (redundant work, counted in stats). In exchange
// there are no atomics and only 2 barriers per round instead of 2-3 per light level.
//
// macOS has no pthread_barrier_t, so we build a sense-reversing barrier from a mutex and a
// condition variable. The mutex hand-off also orders the mailbox reads after the writes.
#include <pthread.h>

#include <vector>

#include "light_common.hpp"

namespace vx {

using namespace detail;

namespace {

class Barrier {
 public:
  explicit Barrier(int n) : n_(n) {
    pthread_mutex_init(&m_, nullptr);
    pthread_cond_init(&c_, nullptr);
  }
  ~Barrier() {
    pthread_cond_destroy(&c_);
    pthread_mutex_destroy(&m_);
  }
  void wait() {
    pthread_mutex_lock(&m_);
    const unsigned gen = gen_;
    if (++count_ == n_) {
      count_ = 0;
      ++gen_;
      pthread_cond_broadcast(&c_);
    } else {
      while (gen == gen_) pthread_cond_wait(&c_, &m_);
    }
    pthread_mutex_unlock(&m_);
  }

 private:
  pthread_mutex_t m_;
  pthread_cond_t c_;
  int n_, count_ = 0;
  unsigned gen_ = 0;
};

struct Msg {
  uint32_t i;  // padded cell index
  uint32_t v;  // proposed light value
};

struct alignas(64) Worker {
  std::vector<uint32_t> q[2][16];       // [channel][level], own cells only
  std::vector<std::vector<Msg>> out;    // outbox per destination thread
  std::vector<uint32_t> cols;           // owned interior columns, packed (x << 16) | z
  LightStats s;
  uint64_t sent = 0;                    // messages sent this round (read by all after barrier)
  uint64_t rounds = 0;
};

struct Shared {
  const World* w;
  uint8_t* A[2];
  int T;
  std::vector<uint16_t> owner;           // per padded column id
  std::vector<int> bottom;               // sky bottom per padded column id
  std::vector<std::vector<Msg>> mail;    // [src * T + dst]
  std::vector<Worker> wk;
  Barrier bar;
  double t_seeded = 0;
  Shared(int T_) : T(T_), mail((size_t)T_ * T_), wk(T_), bar(T_) {}
};

struct Arg { Shared* S; int t; };

void local_dial(const World& w, uint8_t* A, std::vector<uint32_t>* q, const Offsets& O,
                const uint16_t* owner, int t, Worker& me) {
  const uint8_t* B = w.b.data();
  const int32_t dcol[6] = {0, 0, 1, -1, w.pz, -w.pz};  // column-id step per direction
  for (int k = 15; k >= 2; --k) {
    std::vector<uint32_t>& qk = q[k];
    for (size_t j = 0; j < qk.size(); ++j) {
      const uint32_t i = qk[j];
      if (A[i] != k) { ++me.s.stale; continue; }
      ++me.s.expanded;
      const int col = (int)(i / (uint32_t)w.py);
      for (int d = 0; d < 6; ++d) {
        const uint32_t n = i + O.o[d];
        const int a = T.atten[B[n]];
        if (!a) continue;
        const int c = k - a;
        if (c <= 0) continue;
        const int o = d < 2 ? t : owner[col + dcol[d]];
        if (o == t) {
          if (c > A[n]) {
            A[n] = (uint8_t)c;
            ++me.s.raised;
            if (c > 1) q[c].push_back(n);
          }
        } else {
          me.out[o].push_back({n, (uint32_t)c});  // owner decides; we never read its cells
        }
      }
    }
    qk.clear();
  }
}

void* worker_main(void* p) {
  Arg* arg = static_cast<Arg*>(p);
  Shared& S = *arg->S;
  const int t = arg->t, NT = S.T;
  const World& w = *S.w;
  Worker& me = S.wk[t];
  const Offsets O(w);

  // zero: x-slices split evenly (not by ownership), so a barrier follows
  const int X0 = (int)((int64_t)w.px * t / NT), X1 = (int)((int64_t)w.px * (t + 1) / NT);
  zero_slices(w, S.A[0], X0, X1);
  zero_slices(w, S.A[1], X0, X1);
  S.bar.wait();
  for (uint32_t c : me.cols) {
    const int x = (int)(c >> 16), z = (int)(c & 0xffff);
    S.bottom[col_id(w, x, z)] = sky_column(w, S.A[1], x, z);
  }
  S.bar.wait();  // seeding reads neighbour columns' sky bottoms
  for (uint32_t c : me.cols) {
    const int x = (int)(c >> 16), z = (int)(c & 0xffff);
    seed_block_column(w, S.A[0], x, z, [&](uint32_t i, int e) { me.q[0][e].push_back(i); ++me.s.seeds; });
    seed_sky_column(w, S.bottom.data(), x, z, [&](uint32_t i) { me.q[1][15].push_back(i); ++me.s.seeds; });
  }
  S.bar.wait();
  if (t == 0) S.t_seeded = now();

  for (int ch = 0; ch < 2; ++ch) {
    uint8_t* A = S.A[ch];
    for (;;) {
      local_dial(w, A, me.q[ch], O, S.owner.data(), t, me);
      uint64_t cnt = 0;
      for (int d = 0; d < NT; ++d) {
        if (me.out[d].empty()) continue;
        cnt += me.out[d].size();
        S.mail[(size_t)t * NT + d].swap(me.out[d]);  // slot was emptied by its reader
      }
      me.sent = cnt;
      me.s.messages += cnt;
      S.bar.wait();
      for (int s = 0; s < NT; ++s) {
        std::vector<Msg>& m = S.mail[(size_t)s * NT + t];
        for (const Msg& g : m) {
          if (g.v > A[g.i]) {
            A[g.i] = (uint8_t)g.v;
            ++me.s.raised;
            if (g.v > 1) me.q[ch][g.v].push_back(g.i);
          }
        }
        m.clear();
      }
      uint64_t total = 0;
      for (int u = 0; u < NT; ++u) total += S.wk[u].sent;
      S.bar.wait();  // everyone has read every 'sent' before anyone overwrites it
      ++me.rounds;
      if (total == 0) break;
    }
  }
  return nullptr;
}

}  // namespace

void light_pthreads(const World& w, Light& L, const PtOpts& o, LightStats* st) {
  const double t0 = now();
  const size_t N = w.cells();
  if (L.blk.size() != N) { L.blk.resize(N); L.sky.resize(N); }
  const int NT = o.threads < 1 ? 1 : o.threads;
  const int C = o.chunk < 1 ? 1 : o.chunk;

  Shared S(NT);
  S.w = &w;
  S.A[0] = L.blk.data();
  S.A[1] = L.sky.data();
  S.bottom.assign((size_t)w.px * w.pz, 0);
  S.owner.assign((size_t)w.px * w.pz, 0xffff);

  // chunk -> owner, then column lists per owner
  const int ncx = (w.sx + C - 1) / C, ncz = (w.sz + C - 1) / C;
  const int64_t nc = (int64_t)ncx * ncz;
  for (int cx = 0; cx < ncx; ++cx)
    for (int cz = 0; cz < ncz; ++cz) {
      const int64_t id = (int64_t)cx * ncz + cz;
      const int own = o.assign == Assign::Slab ? (int)(id * NT / nc) : (int)(id % NT);
      Worker& wk = S.wk[own];
      for (int x = cx * C; x < std::min(w.sx, (cx + 1) * C); ++x)
        for (int z = cz * C; z < std::min(w.sz, (cz + 1) * C); ++z) {
          S.owner[col_id(w, x, z)] = (uint16_t)own;
          wk.cols.push_back(((uint32_t)x << 16) | (uint32_t)z);
        }
    }
  for (auto& wk : S.wk) wk.out.resize(NT);

  std::vector<pthread_t> tid(NT);
  std::vector<Arg> args(NT);
  for (int t = 0; t < NT; ++t) {
    args[t] = {&S, t};
    pthread_create(&tid[t], nullptr, worker_main, &args[t]);
  }
  for (int t = 0; t < NT; ++t) pthread_join(tid[t], nullptr);
  const double t2 = now();

  if (st) {
    LightStats s{};
    for (auto& wk : S.wk) { add(s, wk.s); s.work_max = std::max(s.work_max, wk.s.expanded); }
    s.rounds = S.wk[0].rounds;
    s.barriers = 3 + 2 * s.rounds;
    s.t_setup = S.t_seeded - t0;
    s.t_prop = t2 - S.t_seeded;
    *st = s;
  }
}

}  // namespace vx
