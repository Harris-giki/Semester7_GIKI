#include "matmul.hpp"

#include <cstddef>
#include <stdexcept>

namespace pdc {

static void check_args(const float* a, const float* b, const float* c, int n) {
    if (n <= 0 || !a || !b || !c)
        throw std::invalid_argument("positive n and valid matrix pointers required");
}

void matmul_naive(const float* a, const float* b, float* c, int n) {
    check_args(a, b, c, n);
    const std::size_t w = static_cast<std::size_t>(n);
    // C[i][j] = row i of A dotted with column j of B.
    // Walking down a column of B jumps n floats each step -> poor cache use.
    for (std::size_t i = 0; i < w; ++i) {
        for (std::size_t j = 0; j < w; ++j) {
            float sum = 0.0f;
            for (std::size_t k = 0; k < w; ++k)
                sum += a[i * w + k] * b[k * w + j];
            c[i * w + j] = sum;
        }
    }
}

void matmul_serial(const float* a, const float* b, float* c, int n) {
    check_args(a, b, c, n);
    const std::size_t w = static_cast<std::size_t>(n);
    for (std::size_t i = 0; i < w; ++i) {
        float* c_row = c + i * w;
        for (std::size_t j = 0; j < w; ++j) c_row[j] = 0.0f;
        // i-k-j: for each A[i][k], add A[i][k] * (row k of B) into row i of C.
        // Both B and C are read along rows, so the inner loop is unit-stride
        // and the compiler can vectorise it.
        for (std::size_t k = 0; k < w; ++k) {
            const float a_ik = a[i * w + k];
            const float* b_row = b + k * w;
            for (std::size_t j = 0; j < w; ++j) c_row[j] += a_ik * b_row[j];
        }
    }
}

} // namespace pdc
