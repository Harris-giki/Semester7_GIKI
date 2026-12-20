#pragma once
// Dense matrix multiplication C = A x B for square, row-major float matrices.
//
// Contract (all implementations):
//   * n > 0; a, b, c point to separate buffers of n*n floats.
//   * element (row, col) lives at matrix[row * n + col].
//   * every call overwrites all of C; A and B are only read.
//   * allocation, input generation and timing belong to the caller.

namespace pdc {

// How the parallel version splits the output matrix between threads.
enum class Strategy {
    rows,  // 1-D: each thread owns whole rows of C
    tiled  // 2-D: each thread owns square tiles of C (cache blocking)
};

// How OpenMP hands out loop iterations (rows or tiles) to threads.
enum class Schedule {
    static_schedule,  // fixed equal blocks decided before the loop starts
    dynamic           // threads grab the next chunk when they finish one
};

struct Options {
    int threads = 4;
    int tile_size = 64;   // only used by Strategy::tiled
    int chunk_size = 0;   // 0 = OpenMP default for the chosen schedule
    Strategy strategy = Strategy::tiled;
    Schedule schedule = Schedule::dynamic;
};

// Textbook i-j-k loop. Kept only as a "what a beginner would write" point of
// comparison; it is NOT the baseline used for speedup.
void matmul_naive(const float* a, const float* b, float* c, int n);

// Serial reference and speedup baseline: i-k-j loop order (unit-stride access
// to B and C). Uses the same loop order as the parallel kernels so speedup
// measures parallelism, not a better loop order.
void matmul_serial(const float* a, const float* b, float* c, int n);

// OpenMP parallel version.
void matmul_openmp(const float* a, const float* b, float* c, int n,
                   const Options& options = {});

const char* to_string(Strategy strategy);
const char* to_string(Schedule schedule);
bool parse_strategy(const char* text, Strategy& out);
bool parse_schedule(const char* text, Schedule& out);

} // namespace pdc
