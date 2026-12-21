// Timing driver. For every world: one warm-up + `reps` timed runs of the serial reference
// and of each parallel configuration; medians, speedup = median serial / median parallel.
// Every parallel output is compared byte-for-byte with the serial output before it is timed.
//
// Lighting:   ./build/bench --exp=E1 --worlds=256x128x256 --impls=serial,omp,pt --threads=2,4,8
// Explosions: ./build/bench --exp=E5 --worlds=256x96x256 --blast=12 --threads=2,4,8
//
// Raw rows (one per run) go to --raw, medians to --summary (both CSV, appended).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "vx/explode.hpp"
#include "vx/light.hpp"
#include "vx/world.hpp"

using namespace vx;

namespace {

double detail_now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Opts {
  std::string exp = "manual";
  std::vector<std::string> worlds = {"128x64x128"};
  uint32_t seed = 1;
  bool arena = false, lit = true;
  std::vector<std::string> impls = {"serial", "omp", "pt"};
  std::vector<int> threads = {2, 4, 8};
  std::vector<std::string> scheds = {"static"};
  std::vector<int> chunks = {16};
  std::vector<std::string> assigns = {"cyclic"};
  int reps = 5, warmup = 1;
  int blast = 0;  // > 0: explosion experiment with a TNT cube of half-size `blast`
  int stream = 0; // > 0: memory bandwidth test on a buffer of this many MB
  std::string raw = "", summary = "";
};

std::vector<std::string> split(const std::string& s) {
  std::vector<std::string> out;
  size_t a = 0;
  while (a <= s.size()) {
    size_t b = s.find(',', a);
    if (b == std::string::npos) b = s.size();
    if (b > a) out.push_back(s.substr(a, b - a));
    a = b + 1;
  }
  return out;
}
std::vector<int> split_int(const std::string& s) {
  std::vector<int> v;
  for (auto& x : split(s)) v.push_back(std::atoi(x.c_str()));
  return v;
}

Opts parse(int argc, char** argv) {
  Opts o;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto val = [&](const char* k) -> const char* {
      size_t n = std::strlen(k);
      return a.compare(0, n, k) == 0 ? a.c_str() + n : nullptr;
    };
    if (auto v = val("--exp=")) o.exp = v;
    else if (auto v = val("--worlds=")) o.worlds = split(v);
    else if (auto v = val("--seed=")) o.seed = (uint32_t)std::atoi(v);
    else if (auto v = val("--arena=")) o.arena = std::atoi(v);
    else if (auto v = val("--lit=")) o.lit = std::atoi(v);
    else if (auto v = val("--impls=")) o.impls = split(v);
    else if (auto v = val("--threads=")) o.threads = split_int(v);
    else if (auto v = val("--scheds=")) o.scheds = split(v);
    else if (auto v = val("--chunks=")) o.chunks = split_int(v);
    else if (auto v = val("--assigns=")) o.assigns = split(v);
    else if (auto v = val("--reps=")) o.reps = std::atoi(v);
    else if (auto v = val("--warmup=")) o.warmup = std::atoi(v);
    else if (auto v = val("--blast=")) o.blast = std::atoi(v);
    else if (auto v = val("--stream=")) o.stream = std::atoi(v);
    else if (auto v = val("--raw=")) o.raw = v;
    else if (auto v = val("--summary=")) o.summary = v;
    else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); std::exit(2); }
  }
  return o;
}

double median(std::vector<double> v) {
  std::sort(v.begin(), v.end());
  const size_t n = v.size();
  return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

FILE* open_csv(const std::string& path, const char* header) {
  if (path.empty()) return nullptr;
  FILE* probe = std::fopen(path.c_str(), "r");
  bool fresh = !probe;
  if (probe) std::fclose(probe);
  FILE* f = std::fopen(path.c_str(), "a");
  if (f && fresh) std::fprintf(f, "%s\n", header);
  return f;
}

struct Run {
  double total, setup, prop;
  LightStats st;
};

struct Ctx {
  Opts o;
  FILE* raw = nullptr;
  FILE* sum = nullptr;
};

void emit(Ctx& c, const std::string& world, size_t cells, const std::string& impl, int threads,
          const std::string& variant, const std::vector<Run>& runs, double serial_med) {
  std::vector<double> tt, ts, tp;
  for (size_t r = 0; r < runs.size(); ++r) {
    tt.push_back(runs[r].total);
    ts.push_back(runs[r].setup);
    tp.push_back(runs[r].prop);
    if (c.raw)
      std::fprintf(c.raw, "%s,%s,%zu,%s,%d,%s,%zu,%.6f,%.6f,%.6f\n", c.o.exp.c_str(), world.c_str(),
                   cells, impl.c_str(), threads, variant.c_str(), r, runs[r].total, runs[r].setup,
                   runs[r].prop);
  }
  const double med = median(tt);
  const double sp = serial_med > 0 ? serial_med / med : 1.0;
  const LightStats& s = runs.back().st;
  const double avg_work = threads > 0 ? (double)s.expanded / threads : 0;
  const double imb = avg_work > 0 ? (double)s.work_max / avg_work : 1.0;
  std::printf("  %-7s T=%-2d %-14s median %9.2f ms (setup %7.2f, prop %8.2f)  min %8.2f max %8.2f"
              "  speedup %5.2fx  eff %4.0f%%  msgs %llu rounds %llu imb %.2f\n",
              impl.c_str(), threads, variant.c_str(), med * 1e3, median(ts) * 1e3, median(tp) * 1e3,
              *std::min_element(tt.begin(), tt.end()) * 1e3, *std::max_element(tt.begin(), tt.end()) * 1e3,
              sp, 100.0 * sp / std::max(1, threads), (unsigned long long)s.messages,
              (unsigned long long)s.rounds, imb);
  std::fflush(stdout);
  if (c.sum)
    std::fprintf(c.sum,
                 "%s,%s,%zu,%s,%d,%s,%zu,%.6f,%.6f,%.6f,%.6f,%.6f,%.4f,%.4f,%llu,%llu,%llu,%llu,%llu,%llu,%.4f\n",
                 c.o.exp.c_str(), world.c_str(), cells, impl.c_str(), threads, variant.c_str(), runs.size(),
                 med, median(ts), median(tp), *std::min_element(tt.begin(), tt.end()),
                 *std::max_element(tt.begin(), tt.end()), sp, sp / std::max(1, threads),
                 (unsigned long long)s.seeds, (unsigned long long)s.expanded, (unsigned long long)s.stale,
                 (unsigned long long)s.messages, (unsigned long long)s.messages * 8,
                 (unsigned long long)s.rounds, imb);
  if (c.raw) std::fflush(c.raw);
  if (c.sum) std::fflush(c.sum);
}

template <class F>
std::vector<Run> repeat(const Opts& o, F&& f) {
  for (int i = 0; i < o.warmup; ++i) f();
  std::vector<Run> runs;
  for (int i = 0; i < o.reps; ++i) runs.push_back(f());
  return runs;
}

void light_experiment(Ctx& c, const World& w, const std::string& wname) {
  const Opts& o = c.o;
  Light ref, L;
  light_serial(w, ref);
  auto timed = [&](auto&& call) {
    LightStats st;
    const auto t0 = std::chrono::steady_clock::now();
    call(st);
    const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return Run{dt, st.t_setup, st.t_prop, st};
  };
  double serial_med = 0;
  bool want_serial = std::find(o.impls.begin(), o.impls.end(), "serial") != o.impls.end();
  {
    // serial is always measured (it is the speedup baseline); printed only if asked for
    auto runs = repeat(o, [&] { return timed([&](LightStats& st) { light_serial(w, L, &st); }); });
    serial_med = median([&] { std::vector<double> v; for (auto& r : runs) v.push_back(r.total); return v; }());
    if (want_serial) emit(c, wname, w.cells(), "serial", 1, "-", runs, serial_med);
  }
  for (const auto& impl : o.impls) {
    if (impl == "omp") {
      for (const auto& sn : o.scheds)
        for (int t : o.threads) {
          const OmpSched s = sn == "dynamic" ? OmpSched::Dynamic : OmpSched::Static;
          light_omp(w, L, t, s);
          if (L.blk != ref.blk || L.sky != ref.sky) { std::printf("MISMATCH omp T=%d\n", t); std::exit(1); }
          auto runs = repeat(o, [&] { return timed([&](LightStats& st) { light_omp(w, L, t, s, &st); }); });
          emit(c, wname, w.cells(), "omp", t, sn, runs, serial_med);
        }
    } else if (impl == "pt") {
      for (const auto& an : o.assigns)
        for (int ch : o.chunks)
          for (int t : o.threads) {
            const PtOpts p{t, ch, an == "slab" ? Assign::Slab : Assign::Cyclic};
            light_pthreads(w, L, p);
            if (L.blk != ref.blk || L.sky != ref.sky) { std::printf("MISMATCH pt T=%d\n", t); std::exit(1); }
            auto runs = repeat(o, [&] { return timed([&](LightStats& st) { light_pthreads(w, L, p, &st); }); });
            emit(c, wname, w.cells(), "pt", t, an + "/C" + std::to_string(ch), runs, serial_med);
          }
    }
  }
}

void blast_experiment(Ctx& c, const World& w0, const std::string& wname) {
  const Opts& o = c.o;
  World w = w0;
  const int cx = w.sx / 2, cy = w.sy / 3, cz = w.sz / 2, r = o.blast;
  for (int x = cx - r; x < cx + r; ++x)
    for (int y = cy - r; y < cy + r; ++y)
      for (int z = cz - r; z < cz + r; ++z)
        if (w.inside(x, y, z)) w.set(x, y, z, TNT);
  const std::vector<uint32_t> centers = {w.idx(cx, cy, cz)};
  World ref = w;
  BlastResult rr = explode_serial(ref, centers);
  std::printf("  blast: %zu blocks destroyed, %d waves, %llu explosions, %llu rays\n", rr.destroyed.size(),
              rr.waves, (unsigned long long)rr.explosions, (unsigned long long)rr.rays);
  auto run_one = [&](int t) {
    World tmp = w;  // copy excluded from the timing
    BlastResult res = t == 0 ? explode_serial(tmp, centers) : explode_omp(tmp, centers, t);
    if (res.destroyed != rr.destroyed || tmp.b != ref.b) { std::printf("MISMATCH blast T=%d\n", t); std::exit(1); }
    LightStats st{};
    st.expanded = res.rays;
    st.rounds = (uint64_t)res.waves;
    return Run{res.seconds, 0, res.seconds, st};
  };
  auto sruns = repeat(o, [&] { return run_one(0); });
  std::vector<double> v;
  for (auto& r2 : sruns) v.push_back(r2.total);
  const double smed = median(v);
  emit(c, wname, w.cells(), "serial", 1, "blast", sruns, smed);
  for (int t : o.threads) emit(c, wname, w.cells(), "omp", t, "blast", repeat(o, [&] { return run_one(t); }), smed);
}


// Memory bandwidth ceiling: the light setup phase is a memset + a streaming read of the
// block array, so this shows how far any thread count can push it on this machine.
void stream_experiment(Ctx& c) {
  const size_t n = (size_t)c.o.stream << 20;
  std::vector<uint8_t> buf(n, 1);
  std::vector<int> ts = c.o.threads;
  ts.insert(ts.begin(), 1);
  for (int t : ts) {
    std::vector<Run> wr, rd;
    for (int r = 0; r < c.o.warmup + c.o.reps; ++r) {
      double t0 = detail_now();
#pragma omp parallel for num_threads(t) schedule(static)
      for (int64_t k = 0; k < 64; ++k) std::memset(buf.data() + n / 64 * k, r & 0xff, n / 64);
      double t1 = detail_now();
      uint64_t sum = 0;
#pragma omp parallel for num_threads(t) schedule(static) reduction(+ : sum)
      for (int64_t k = 0; k < (int64_t)(n / 8); ++k) sum += reinterpret_cast<const uint64_t*>(buf.data())[k];
      double t2 = detail_now();
      if (sum == 42) std::printf(" ");
      if (r >= c.o.warmup) { wr.push_back(Run{t1 - t0, 0, 0, {}}); rd.push_back(Run{t2 - t1, 0, 0, {}}); }
    }
    std::vector<double> a, b;
    for (auto& x : wr) a.push_back(x.total);
    for (auto& x : rd) b.push_back(x.total);
    const double gw = n / median(a) / 1e9, gr = n / median(b) / 1e9;
    std::printf("  stream T=%-2d write %6.1f GB/s  read %6.1f GB/s\n", t, gw, gr);
    if (c.sum) std::fprintf(c.sum, "%s,stream%dMB,%zu,stream,%d,write_read,%d,%.6f,%.6f,%.6f,0,0,%.4f,%.4f,0,0,0,0,0,0,0\n",
                            c.o.exp.c_str(), c.o.stream, n, t, c.o.reps, median(a), median(a), median(b), gw, gr);
  }
}

}  // namespace

int main(int argc, char** argv) {
  Ctx c;
  c.o = parse(argc, argv);
  c.raw = open_csv(c.o.raw, "exp,world,cells,impl,threads,variant,rep,total_s,setup_s,prop_s");
  c.sum = open_csv(c.o.summary,
                   "exp,world,cells,impl,threads,variant,reps,median_s,median_setup_s,median_prop_s,min_s,"
                   "max_s,speedup,efficiency,seeds,expanded,stale,messages,comm_bytes,rounds,imbalance");
  if (c.o.stream > 0) { stream_experiment(c); return 0; }
  for (const auto& ws : c.o.worlds) {
    int sx = 0, sy = 0, sz = 0;
    if (std::sscanf(ws.c_str(), "%dx%dx%d", &sx, &sy, &sz) != 3) { std::fprintf(stderr, "bad world %s\n", ws.c_str()); return 2; }
    World w(sx, sy, sz);
    GenParams p;
    p.seed = c.o.seed;
    p.arena = c.o.arena;
    p.lit_district = c.o.lit;
    generate(w, p);
    std::printf("[%s] world %s (%zu padded cells, seed %u)\n", c.o.exp.c_str(), ws.c_str(), w.cells(), p.seed);
    if (c.o.blast > 0) blast_experiment(c, w, ws);
    else light_experiment(c, w, ws);
  }
  if (c.raw) std::fclose(c.raw);
  if (c.sum) std::fclose(c.sum);
  return 0;
}
