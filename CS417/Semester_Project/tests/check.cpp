// Correctness tests: the parallel version must reproduce the serial reference.
//
// Three groups, as required by the project brief:
//   NORMAL            ordinary sizes that divide evenly
//   PDCRemainder-737  uneven partition: n = 737 = 11 x 67 (prime factors only)
//                     so it never divides evenly by thread counts or tile sizes
//   BOUNDARY          n = 1, more threads than rows, n just below / at / above
//                     the tile size, and invalid arguments
//
// Integer inputs are compared EXACTLY (bit for bit). Float inputs use the
// tolerance |got - ref| <= 1e-3 + 1e-3 * |ref| (see include/inputs.hpp); we
// also report whether they happened to be bit-identical.

#include "inputs.hpp"
#include "matmul.hpp"

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

using namespace pdc;

static int g_checks = 0;
static int g_failures = 0;

static void record(bool ok, const std::string& line) {
    ++g_checks;
    if (!ok) ++g_failures;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", line.c_str());
}

// Double-precision i-j-k reference, used to check that the float serial
// reference itself is close to the true product.
static Matrix multiply_double(const Matrix& a, const Matrix& b, int n) {
    Matrix c(static_cast<std::size_t>(n) * n);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            double s = 0;
            for (int k = 0; k < n; ++k)
                s += static_cast<double>(a[i * n + k]) * b[k * n + j];
            c[i * n + j] = static_cast<float>(s);
        }
    return c;
}

struct Case {
    std::string group;
    int n;
    std::string kind;  // random | integer | identity
    std::vector<int> threads;
    std::vector<int> tiles;
};

static void run_case(const Case& tc) {
    Matrix a, b;
    fill_inputs(a, b, tc.n, tc.kind, 2026u + static_cast<unsigned>(tc.n));
    const bool exact = tc.kind != "random";
    const std::size_t count = static_cast<std::size_t>(tc.n) * tc.n;

    char head[160];
    std::snprintf(head, sizeof head, "[%s] n=%d %s", tc.group.c_str(), tc.n, tc.kind.c_str());

    Matrix ref(count), tmp(count);
    matmul_serial(a.data(), b.data(), ref.data(), tc.n);

    // 1) Sanity-check the serial reference itself.
    if (tc.kind == "identity") {
        const Comparison r = compare(ref, a, true);
        record(r.mismatches == 0, std::string(head) + " serial: C == A (identity)");
    } else if (tc.n <= 737) {
        const Comparison r = compare(ref, multiply_double(a, b, tc.n), exact);
        char line[256];
        std::snprintf(line, sizeof line, "%s serial vs double-precision reference: max_abs_err=%.3g",
                      head, r.max_abs_error);
        record(r.mismatches == 0, line);
    }
    matmul_naive(a.data(), b.data(), tmp.data(), tc.n);
    {
        const Comparison r = compare(tmp, ref, exact);
        record(r.mismatches == 0, std::string(head) + " naive i-j-k vs serial i-k-j");
    }

    // 2) Every parallel configuration against the serial reference.
    for (Strategy st : {Strategy::rows, Strategy::tiled}) {
        for (Schedule sc : {Schedule::static_schedule, Schedule::dynamic}) {
            for (int t : tc.threads) {
                const std::vector<int> tiles = st == Strategy::tiled ? tc.tiles : std::vector<int>{0};
                for (int tile : tiles) {
                    Options o;
                    o.strategy = st;
                    o.schedule = sc;
                    o.threads = t;
                    if (tile) o.tile_size = tile;
                    // Poison C first so a skipped element can't pass by accident.
                    std::fill(tmp.begin(), tmp.end(), 12345.0f);
                    matmul_openmp(a.data(), b.data(), tmp.data(), tc.n, o);
                    const Comparison r = compare(tmp, ref, exact);
                    char line[256];
                    std::snprintf(line, sizeof line,
                                  "%s %-5s %-7s threads=%-2d tile=%-3s max_abs_err=%.3g %s",
                                  head, to_string(st), to_string(sc), t,
                                  tile ? std::to_string(tile).c_str() : "-", r.max_abs_error,
                                  exact ? "(exact rule)" : (r.exact ? "(bit-identical)" : "(within tol)"));
                    record(r.mismatches == 0, line);
                }
            }
        }
    }
}

template <class F>
static void expect_throw(const char* what, F f) {
    bool threw = false;
    try { f(); } catch (const std::invalid_argument&) { threw = true; }
    record(threw, std::string("[BOUNDARY] rejects ") + what);
}

int main() {
    const std::vector<int> threads = {1, 2, 3, 4, 7, 10};

    std::printf("== NORMAL ==\n");
    run_case({"NORMAL", 256, "random", threads, {32, 64, 128}});
    run_case({"NORMAL", 512, "random", {2, 4, 10}, {64, 128}});
    run_case({"NORMAL", 512, "integer", {2, 4, 10}, {64, 128}});
    run_case({"NORMAL", 512, "identity", {4}, {64}});

    // 737 rows over 4 threads = 184,184,184,185 rows; over 10 threads = 73 or 74;
    // 64-wide tiles -> 12 x 12 grid whose last row/column is only 33 wide;
    // 32-wide tiles -> 24 x 24 grid whose last row/column is only 1 wide;
    // 128-wide tiles -> 6 x 6 grid (only 36 tasks) whose last row/column is 97 wide.
    std::printf("== PDCRemainder-737 (uneven partition) ==\n");
    run_case({"PDCRemainder-737", 737, "random", threads, {32, 64, 128}});
    run_case({"PDCRemainder-737", 737, "integer", threads, {32, 64, 128}});

    std::printf("== BOUNDARY ==\n");
    run_case({"BOUNDARY", 1, "integer", {1, 4, 10}, {64}});         // 1x1 matrix
    run_case({"BOUNDARY", 2, "random", {10}, {64}});                // threads > rows
    run_case({"BOUNDARY", 3, "integer", {10}, {1, 2, 64}});         // tile of 1, tile > n
    run_case({"BOUNDARY", 63, "integer", {4}, {64}});               // one tile, partial
    run_case({"BOUNDARY", 64, "integer", {4}, {64}});               // exactly one tile
    run_case({"BOUNDARY", 65, "integer", {4}, {64}});               // 1-wide edge tile
    run_case({"BOUNDARY", 129, "integer", {4, 10}, {128}});         // 1-wide edge, T = 128
    run_case({"BOUNDARY", 1, "identity", {4}, {64}});

    float x = 1.0f, y = 1.0f, z = 0.0f;
    expect_throw("n = 0 (serial)", [&] { matmul_serial(&x, &y, &z, 0); });
    expect_throw("null pointer (serial)", [&] { matmul_serial(nullptr, &y, &z, 1); });
    expect_throw("n = 0 (openmp)", [&] { matmul_openmp(&x, &y, &z, 0); });
    expect_throw("threads = 0", [&] { Options o; o.threads = 0; matmul_openmp(&x, &y, &z, 1, o); });
    expect_throw("tile = 0", [&] { Options o; o.tile_size = 0; matmul_openmp(&x, &y, &z, 1, o); });

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
