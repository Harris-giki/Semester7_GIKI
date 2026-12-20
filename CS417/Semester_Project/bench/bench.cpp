// Benchmark driver: times the serial baseline and every requested parallel
// configuration, verifies each parallel result, and writes two CSV files.
//
//   raw CSV      one row per timed run
//   summary CSV  one row per configuration: median/min/max time, speedup,
//                efficiency, GFLOP/s, outlier count, correctness
//
// Timing protocol
//   * inputs are generated once per size (seed 2026) and are NOT timed
//   * every configuration gets 1 untimed warm-up run (page faults, thread pool
//     start-up), then --reps timed runs measured with omp_get_wtime()
//   * speedup = median(serial time) / median(parallel time)
//   * a run is flagged as an outlier if it is > 25% away from its median
//
// Example
//   ./build/bench --sizes=1024,2048 --threads=2,4,10 --reps=5
//                 --strategies=rows,tiled --schedules=static,dynamic
//                 --tiles=64 --naive --raw=results/raw.csv --summary=results/summary.csv

#include "inputs.hpp"
#include "matmul.hpp"

#include <omp.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace pdc;

namespace {

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ','))
        if (!item.empty()) out.push_back(item);
    return out;
}

std::vector<int> split_ints(const std::string& s) {
    std::vector<int> out;
    for (const auto& x : split(s)) out.push_back(std::atoi(x.c_str()));
    return out;
}

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    const std::size_t m = v.size() / 2;
    return v.size() % 2 ? v[m] : 0.5 * (v[m - 1] + v[m]);
}

struct Args {
    std::vector<int> sizes{1024};
    std::vector<int> threads{2, 4, 10};
    std::vector<int> tiles{64};
    std::vector<std::string> strategies{"rows", "tiled"};
    std::vector<std::string> schedules{"static", "dynamic"};
    int reps = 5;
    int serial_reps = -1;  // default: same as reps
    bool naive = false;
    std::string label = "run";
    std::string raw = "results/raw.csv";
    std::string summary = "results/summary.csv";
};

Args parse(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        std::string s = argv[i];
        auto val = [&](const char* key) -> const char* {
            const std::size_t len = std::strlen(key);
            return s.compare(0, len, key) == 0 ? s.c_str() + len : nullptr;
        };
        if (auto v = val("--sizes=")) a.sizes = split_ints(v);
        else if (auto v = val("--threads=")) a.threads = split_ints(v);
        else if (auto v = val("--tiles=")) a.tiles = split_ints(v);
        else if (auto v = val("--strategies=")) a.strategies = split(v);
        else if (auto v = val("--schedules=")) a.schedules = split(v);
        else if (auto v = val("--reps=")) a.reps = std::atoi(v);
        else if (auto v = val("--serial-reps=")) a.serial_reps = std::atoi(v);
        else if (auto v = val("--label=")) a.label = v;
        else if (auto v = val("--raw=")) a.raw = v;
        else if (auto v = val("--summary=")) a.summary = v;
        else if (s == "--naive") a.naive = true;
        else {
            std::cerr << "unknown argument: " << s << "\n";
            std::exit(2);
        }
    }
    if (a.serial_reps < 0) a.serial_reps = a.reps;
    if (a.reps < 3 || a.serial_reps < 3) {
        std::cerr << "the brief requires at least 3 repetitions\n";
        std::exit(2);
    }
    return a;
}

std::ofstream open_csv(const std::string& path, const char* header) {
    std::ifstream probe(path);
    const bool fresh = !probe.good() || probe.peek() == std::ifstream::traits_type::eof();
    std::ofstream out(path, std::ios::app);
    if (!out) {
        std::cerr << "cannot write " << path << "\n";
        std::exit(1);
    }
    if (fresh) out << header << "\n";
    return out;
}

} // namespace

int main(int argc, char** argv) {
    const Args args = parse(argc, argv);

    std::ofstream raw = open_csv(args.raw, "label,n,impl,strategy,schedule,threads,tile,rep,seconds");
    std::ofstream sum = open_csv(
        args.summary,
        "label,n,impl,strategy,schedule,threads,tile,reps,median_s,min_s,max_s,"
        "speedup,efficiency,gflops,outliers,max_abs_err,correct");

    for (int n : args.sizes) {
        Matrix a, b;
        fill_inputs(a, b, n, "random", 2026u);
        const std::size_t count = static_cast<std::size_t>(n) * n;
        Matrix ref(count), c(count);
        const double flops = 2.0 * n * static_cast<double>(n) * n;

        // Time one configuration: warm-up + reps, returns per-run seconds.
        auto time_runs = [&](int reps, const std::function<void(float*)>& run,
                             const char* impl, const char* strat, const char* sched,
                             int threads, int tile) {
            run(c.data());  // warm-up, not timed
            std::vector<double> t;
            for (int r = 0; r < reps; ++r) {
                const double t0 = omp_get_wtime();
                run(c.data());
                const double t1 = omp_get_wtime();
                t.push_back(t1 - t0);
                raw << args.label << ',' << n << ',' << impl << ',' << strat << ',' << sched
                    << ',' << threads << ',' << tile << ',' << r + 1 << ',' << (t1 - t0) << "\n";
            }
            return t;
        };

        auto summarise = [&](const std::vector<double>& t, double serial_median,
                             const char* impl, const char* strat, const char* sched,
                             int threads, int tile, const Comparison& cmp) {
            const double med = median(t);
            int outliers = 0;
            for (double x : t)
                if (x > 1.25 * med || x < 0.75 * med) ++outliers;
            const double speedup = serial_median / med;
            sum << args.label << ',' << n << ',' << impl << ',' << strat << ',' << sched << ','
                << threads << ',' << tile << ',' << t.size() << ',' << med << ','
                << *std::min_element(t.begin(), t.end()) << ','
                << *std::max_element(t.begin(), t.end()) << ',' << speedup << ','
                << speedup / threads << ',' << flops / med / 1e9 << ',' << outliers << ','
                << cmp.max_abs_error << ',' << (cmp.mismatches == 0 ? "yes" : "NO") << "\n";
            std::printf("n=%-5d %-7s %-6s %-8s t=%-3d tile=%-4d median=%9.4f s  speedup=%6.2fx  "
                        "%7.2f GFLOP/s  outliers=%d  %s\n",
                        n, impl, strat, sched, threads, tile, med, speedup, flops / med / 1e9,
                        outliers, cmp.mismatches == 0 ? "OK" : "WRONG RESULT");
            std::fflush(stdout);
        };

        // Serial baseline (also produces the reference output).
        auto serial_t = time_runs(
            args.serial_reps, [&](float* out) { matmul_serial(a.data(), b.data(), out, n); },
            "serial", "-", "-", 1, 0);
        ref = c;
        const double serial_med = median(serial_t);
        summarise(serial_t, serial_med, "serial", "-", "-", 1, 0, Comparison{});

        if (args.naive) {
            auto t = time_runs(
                args.serial_reps, [&](float* out) { matmul_naive(a.data(), b.data(), out, n); },
                "naive", "-", "-", 1, 0);
            summarise(t, serial_med, "naive", "-", "-", 1, 0, compare(c, ref, false));
        }

        for (const auto& st_name : args.strategies) {
            Strategy st;
            if (!parse_strategy(st_name.c_str(), st)) {
                std::cerr << "bad strategy " << st_name << "\n";
                return 2;
            }
            const std::vector<int> tiles = st == Strategy::tiled ? args.tiles : std::vector<int>{0};
            for (const auto& sc_name : args.schedules) {
                Schedule sc;
                if (!parse_schedule(sc_name.c_str(), sc)) {
                    std::cerr << "bad schedule " << sc_name << "\n";
                    return 2;
                }
                for (int threads : args.threads) {
                    for (int tile : tiles) {
                        Options o;
                        o.strategy = st;
                        o.schedule = sc;
                        o.threads = threads;
                        if (tile) o.tile_size = tile;
                        auto t = time_runs(
                            args.reps,
                            [&](float* out) { matmul_openmp(a.data(), b.data(), out, n, o); },
                            "openmp", st_name.c_str(), sc_name.c_str(), threads, tile);
                        summarise(t, serial_med, "openmp", st_name.c_str(), sc_name.c_str(),
                                  threads, tile, compare(c, ref, false));
                    }
                }
            }
        }
    }
    return 0;
}
