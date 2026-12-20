#include "matmul.hpp"

#include <omp.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace pdc {
namespace {

// ---------------------------------------------------------------------------
// Strategy 1: row partitioning (1-D).
// Work unit = one row of C. Thread t writes only the rows it was given, so no
// two threads ever write the same element: no locks or atomics are needed.
// A and B are shared read-only. The only synchronisation is the implicit
// barrier at the end of the parallel for.
// ---------------------------------------------------------------------------
void multiply_rows(const float* a, const float* b, float* c, int n, int threads) {
    const std::size_t w = static_cast<std::size_t>(n);

    #pragma omp parallel for schedule(runtime) num_threads(threads)
    for (int i = 0; i < n; ++i) {
        float* c_row = c + static_cast<std::size_t>(i) * w;
        for (std::size_t j = 0; j < w; ++j) c_row[j] = 0.0f;
        for (std::size_t k = 0; k < w; ++k) {
            const float a_ik = a[static_cast<std::size_t>(i) * w + k];
            const float* b_row = b + k * w;
            for (std::size_t j = 0; j < w; ++j) c_row[j] += a_ik * b_row[j];
        }
    }
}

// ---------------------------------------------------------------------------
// Strategy 2: tile partitioning (2-D, cache blocked).
// Work unit = one T x T tile of C. collapse(2) turns the tile grid into one
// pool of (tile_row, tile_col) tasks. The thread that owns a tile loops over
// ALL k-tiles itself. Splitting the k loop across threads would make two
// threads add into the same C element (a data race) and need a reduction.
// Edge tiles are clamped with std::min so any n works (n need not divide T).
//
// Each thread accumulates its current tile in a PRIVATE T x T buffer and copies
// it into C once the tile is finished. Because the buffer cannot overlap A or
// B (__restrict), the compiler drops its per-loop aliasing checks and keeps the
// inner loop tight. Cost: T*T*4 bytes of extra memory per thread
// (16 KiB at T = 64), plus one copy of each tile into C.
// ---------------------------------------------------------------------------
void multiply_tiles(const float* a, const float* b, float* c, int n, int threads,
                    int tile) {
    const std::size_t w = static_cast<std::size_t>(n);
    const int tiles = (n + tile - 1) / tile;

    #pragma omp parallel num_threads(threads)
    {
        std::vector<float> buffer(static_cast<std::size_t>(tile) * tile);  // private
        float* __restrict acc = buffer.data();

        #pragma omp for collapse(2) schedule(runtime)
        for (int tr = 0; tr < tiles; ++tr) {
            for (int tc = 0; tc < tiles; ++tc) {
                const int r0 = tr * tile, rows = std::min(tile, n - r0);
                const int c0 = tc * tile, cols = std::min(tile, n - c0);

                std::memset(acc, 0, sizeof(float) * tile * rows);

                // k-tiles in increasing order -> every C element is summed in
                // exactly the same order as the serial i-k-j reference.
                for (int k0 = 0; k0 < n; k0 += tile) {
                    const int k1 = std::min(k0 + tile, n);
                    for (int i = 0; i < rows; ++i) {
                        float* __restrict acc_row = acc + static_cast<std::size_t>(i) * tile;
                        const float* a_row = a + (r0 + i) * w;
                        for (int k = k0; k < k1; ++k) {
                            const float a_ik = a_row[k];
                            const float* __restrict b_row = b + k * w + c0;
                            for (int j = 0; j < cols; ++j) acc_row[j] += a_ik * b_row[j];
                        }
                    }
                }

                // Assembly: the finished tile goes to its final place in C.
                for (int i = 0; i < rows; ++i)
                    std::memcpy(c + (r0 + i) * w + c0, acc + static_cast<std::size_t>(i) * tile,
                                sizeof(float) * cols);
            }
        }
    }
}

} // namespace

void matmul_openmp(const float* a, const float* b, float* c, int n,
                   const Options& o) {
    if (n <= 0 || !a || !b || !c || o.threads <= 0 || o.tile_size <= 0 ||
        o.chunk_size < 0)
        throw std::invalid_argument("positive n/threads/tile and valid pointers required");

    // The loops use schedule(runtime), so the schedule is chosen here.
    // A chunk size of 0 asks OpenMP for its default:
    //   static  -> one contiguous block of ~n/threads iterations per thread
    //   dynamic -> chunks of 1 iteration handed out on demand
    omp_sched_t prev_kind;
    int prev_chunk;
    omp_get_schedule(&prev_kind, &prev_chunk);
    omp_set_schedule(o.schedule == Schedule::dynamic ? omp_sched_dynamic : omp_sched_static,
                     o.chunk_size);

    if (o.strategy == Strategy::rows)
        multiply_rows(a, b, c, n, o.threads);
    else
        multiply_tiles(a, b, c, n, o.threads, o.tile_size);

    omp_set_schedule(prev_kind, prev_chunk);
}

const char* to_string(Strategy s) { return s == Strategy::rows ? "rows" : "tiled"; }
const char* to_string(Schedule s) {
    return s == Schedule::dynamic ? "dynamic" : "static";
}
bool parse_strategy(const char* t, Strategy& out) {
    if (!std::strcmp(t, "rows")) { out = Strategy::rows; return true; }
    if (!std::strcmp(t, "tiled")) { out = Strategy::tiled; return true; }
    return false;
}
bool parse_schedule(const char* t, Schedule& out) {
    if (!std::strcmp(t, "static")) { out = Schedule::static_schedule; return true; }
    if (!std::strcmp(t, "dynamic")) { out = Schedule::dynamic; return true; }
    return false;
}

} // namespace pdc
