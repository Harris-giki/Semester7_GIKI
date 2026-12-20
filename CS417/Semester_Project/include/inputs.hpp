#pragma once
// Deterministic input generation and output comparison shared by the tests
// and the benchmark, so every run uses identical matrices for a given seed.

#include <cmath>
#include <cstddef>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace pdc {

using Matrix = std::vector<float>;

// Input kinds:
//   random   : floats uniformly in [-1, 1]            (floating-point test)
//   integer  : whole numbers in [-4, 4] stored as float (exact test: every
//              product and partial sum is an integer below 2^24, so float
//              arithmetic is exact and results must match bit for bit)
//   identity : A random, B = I, so C must equal A exactly
inline void fill_inputs(Matrix& a, Matrix& b, int n, const std::string& kind,
                        unsigned seed) {
    const std::size_t count = static_cast<std::size_t>(n) * n;
    a.assign(count, 0.0f);
    b.assign(count, 0.0f);
    std::mt19937 rng(seed);
    if (kind == "random" || kind == "identity") {
        std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
        for (auto& x : a) x = dist(rng);
        if (kind == "random")
            for (auto& x : b) x = dist(rng);
        else
            for (int i = 0; i < n; ++i) b[static_cast<std::size_t>(i) * n + i] = 1.0f;
    } else if (kind == "integer") {
        std::uniform_int_distribution<int> dist(-4, 4);
        for (auto& x : a) x = static_cast<float>(dist(rng));
        for (auto& x : b) x = static_cast<float>(dist(rng));
    } else {
        throw std::invalid_argument("unknown input kind: " + kind);
    }
}

// Floating-point tolerance used for every float comparison in this project:
//   |got - ref| <= ABS_TOL + REL_TOL * |ref|
constexpr double ABS_TOL = 1e-3;
constexpr double REL_TOL = 1e-3;

struct Comparison {
    double max_abs_error = 0.0;
    std::size_t mismatches = 0;  // elements outside tolerance (or exact rule)
    bool exact = true;           // every element bit-identical
};

inline Comparison compare(const Matrix& got, const Matrix& ref, bool require_exact) {
    Comparison r;
    if (got.size() != ref.size()) {
        r.mismatches = ref.size();
        r.exact = false;
        return r;
    }
    for (std::size_t i = 0; i < ref.size(); ++i) {
        const double diff = std::fabs(static_cast<double>(got[i]) - ref[i]);
        if (!(diff <= r.max_abs_error)) r.max_abs_error = std::isnan(diff) ? INFINITY : diff;
        if (got[i] != ref[i]) r.exact = false;
        const bool ok = require_exact ? got[i] == ref[i]
                                      : std::isfinite(got[i]) &&
                                            diff <= ABS_TOL + REL_TOL * std::fabs(ref[i]);
        if (!ok) ++r.mismatches;
    }
    return r;
}

} // namespace pdc
