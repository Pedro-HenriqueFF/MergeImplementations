#define _POSIX_C_SOURCE 200809L

#include "harness.h"
#include "utils.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BASE_SEED UINT64_C(2000)

typedef struct {
    uint64_t sum;
    uint64_t xr;
} MultisetHash;

static inline uint64_t mix64(uint64_t x) {
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

static MultisetHash multiset_hash(const int *arr, size_t count) {
    uint64_t sum = 0;
    uint64_t xr = 0;
    for (size_t i = 0; i < count; i++) {
        uint64_t h = mix64((uint64_t)(uint32_t)arr[i]);
        sum += h;
        xr ^= h;
    }
    MultisetHash out = { sum, xr };
    return out;
}

const char *alloc_mode_name(AllocMode mode) {
    return (mode == ALLOC_MODE_PREALLOC) ? "prealloc" : "internal";
}

void *alloc_aligned64(size_t bytes) {
    const size_t align = 64;
    if (bytes == 0) {
        bytes = align;
    }
    if (bytes > SIZE_MAX - (align - 1)) {
        return NULL;
    }
    size_t aligned_bytes = ((bytes + align - 1) / align) * align;
    return aligned_alloc(align, aligned_bytes);
}

size_t calc_batch_count(size_t n, size_t working_set_bytes) {
    size_t arr_bytes = n * sizeof(int);
    if (arr_bytes == 0 || working_set_bytes <= arr_bytes) {
        return 1;
    }
    return (working_set_bytes + arr_bytes - 1) / arr_bytes;
}

#ifndef COUNT_OPS

typedef struct {
#if defined(CLOCK_MONOTONIC)
    struct timespec ts;
#else
    clock_t clk;
#endif
} BenchClock;

static BenchClock bench_clock_now(void) {
    BenchClock t;
#if defined(CLOCK_MONOTONIC)
    clock_gettime(CLOCK_MONOTONIC, &t.ts);
#else
    t.clk = clock();
#endif
    return t;
}

static double bench_clock_diff_ms(BenchClock start, BenchClock end) {
#if defined(CLOCK_MONOTONIC)
    int64_t sec = (int64_t)end.ts.tv_sec - (int64_t)start.ts.tv_sec;
    int64_t nsec = (int64_t)end.ts.tv_nsec - (int64_t)start.ts.tv_nsec;
    int64_t total_ns = sec * INT64_C(1000000000) + nsec;
    return (double)total_ns * 1e-6;
#else
    return ((double)(end.clk - start.clk) / (double)CLOCKS_PER_SEC) * 1000.0;
#endif
}

void benchmark_run_case(const Algorithm *algos, size_t algo_count,
                        BatchFillFn fill_fn, const void *fill_ctx,
                        bool stochastic, uint64_t case_id,
                        const char *case_label,
                        size_t n, size_t batch_count,
                        int *base_batch, int *work_batch,
                        AllocMode alloc_mode,
                        int num_seeds, double *samples,
                        BenchStats *stats_out) {
    const size_t batch_elems = batch_count * n;
    const size_t batch_bytes = batch_elems * sizeof(int);
    MultisetHash expected_hash = { 0, 0 };

    int *scratch = NULL;
    if (alloc_mode == ALLOC_MODE_PREALLOC) {
        size_t scratch_elems = (n / 2 > 0) ? (n / 2) : 1;
        size_t scratch_bytes = scratch_elems * sizeof(int);
        scratch = alloc_aligned64(scratch_bytes);
        if (!scratch) {
            fprintf(stderr, "ERROR: Failed to allocate scratch buffer (%zu bytes)\n",
                    scratch_bytes);
            exit(EXIT_FAILURE);
        }
        /* Pre-touch all pages outside the timed loop to eliminate first-touch faults. */
        memset(scratch, 0, scratch_bytes);
    }

    if (!stochastic) {
        RngState det_rng;
        rng_seed(&det_rng, BASE_SEED ^ (case_id << 16));
        fill_fn(base_batch, n, batch_count, &det_rng, fill_ctx);
        expected_hash = multiset_hash(base_batch, batch_elems);
    }

    /* Single-array warm-up per algorithm */
    {
        if (stochastic) {
            RngState warmup_rng;
            rng_seed(&warmup_rng, (BASE_SEED - 1) ^ (case_id << 16));
            fill_fn(base_batch, n, 1, &warmup_rng, fill_ctx);
        }
        for (size_t a = 0; a < algo_count; a++) {
            memcpy(work_batch, base_batch, n * sizeof(int));
            if (alloc_mode == ALLOC_MODE_PREALLOC) {
                algos[a].fn_buf(work_batch, n, scratch);
            } else {
                algos[a].fn(work_batch, n);
            }
        }
    }

    for (int seed_idx = 0; seed_idx < num_seeds; seed_idx++) {
        if (stochastic) {
            uint64_t seed = BASE_SEED
                            ^ (uint64_t)seed_idx
                            ^ (case_id << 16)
                            ^ ((uint64_t)n << 32);
            RngState rng;
            rng_seed(&rng, seed);
            fill_fn(base_batch, n, batch_count, &rng, fill_ctx);
            expected_hash = multiset_hash(base_batch, batch_elems);
        }

        /* Interleave algorithms and rotate starting order across seeds */
        for (size_t step = 0; step < algo_count; step++) {
            size_t a = (step + (size_t)seed_idx) % algo_count;

            memcpy(work_batch, base_batch, batch_bytes);

           BenchClock start = bench_clock_now();
            if (alloc_mode == ALLOC_MODE_PREALLOC) {
                for (size_t b = 0; b < batch_count; b++) {
                    algos[a].fn_buf(work_batch + b * n, n, scratch);
                }
            } else {
                for (size_t b = 0; b < batch_count; b++) {
                    algos[a].fn(work_batch + b * n, n);
                }
            }
            BenchClock end = bench_clock_now();

            for (size_t b = 0; b < batch_count; b++) {
                if (!is_sorted(work_batch + b * n, n)) {
                    fprintf(stderr,
                            "ERROR: '%s' failed to sort '%s' (n=%zu, seed=%d, batch=%zu)\n",
                            algos[a].name, case_label, n, seed_idx, b);
                    free(scratch);
                    exit(EXIT_FAILURE);
                }
            }

            MultisetHash actual_hash = multiset_hash(work_batch, batch_elems);
            if (actual_hash.sum != expected_hash.sum || actual_hash.xr != expected_hash.xr) {
                fprintf(stderr,
                        "ERROR: '%s' corrupted elements on '%s' (n=%zu, seed=%d)\n",
                        algos[a].name, case_label, n, seed_idx);
                free(scratch);
                exit(EXIT_FAILURE);
            }

            samples[a * (size_t)num_seeds + (size_t)seed_idx] =
                bench_clock_diff_ms(start, end) / (double)batch_count;
        }
    }

    for (size_t a = 0; a < algo_count; a++) {
        stats_out[a] = stats_compute(samples + a * (size_t)num_seeds, (size_t)num_seeds);
    }

    free(scratch);
}

#else
void benchmark_count_case(const Algorithm *algos, size_t algo_count,
                          BatchFillFn fill_fn, const void *fill_ctx,
                          bool stochastic, uint64_t case_id,
                          const char *case_label,
                          size_t n,
                          int *base_arr, int *work_arr,
                          AllocMode alloc_mode,
                          int num_seeds, OpCounts *samples,
                          OpCounts *medians_out) {
    const size_t arr_bytes = n * sizeof(int);
    MultisetHash expected_hash = {0, 0};

    int *scratch = NULL;
    if (alloc_mode == ALLOC_MODE_PREALLOC) {
        size_t scratch_elems = (n / 2 > 0) ? (n / 2) : 1;
        scratch = alloc_aligned64(scratch_elems * sizeof(int));
        if (!scratch) {
            fprintf(stderr, "ERROR: Failed to allocate scratch buffer (%zu bytes)\n",
                    scratch_elems * sizeof(int));
            exit(EXIT_FAILURE);
        }
    }

    int effective_seeds = stochastic ? num_seeds : 1;

    for (int seed_idx = 0; seed_idx < effective_seeds; seed_idx++) {
        uint64_t seed = stochastic
                            ? (BASE_SEED ^ (uint64_t)seed_idx ^ (case_id << 16) ^ ((uint64_t)n << 32))
                            : (BASE_SEED ^ (case_id << 16));
        RngState rng;
        rng_seed(&rng, seed);
        fill_fn(base_arr, n, 1, &rng, fill_ctx);
        expected_hash = multiset_hash(base_arr, n);

        for (size_t a = 0; a < algo_count; a++) {
            memcpy(work_arr, base_arr, arr_bytes);

            op_counts_reset();
            if (alloc_mode == ALLOC_MODE_PREALLOC) {
                algos[a].fn_buf(work_arr, n, scratch);
            } else {
                algos[a].fn(work_arr, n);
            }
            OpCounts c = op_counts_get();

            if (!is_sorted(work_arr, n)) {
                fprintf(stderr,
                        "ERROR: '%s' failed to sort '%s' (n=%zu, seed=%d)\n",
                        algos[a].name, case_label, n, seed_idx);
                free(scratch);
                exit(EXIT_FAILURE);
            }

            MultisetHash actual_hash = multiset_hash(work_arr, n);
            if (actual_hash.sum != expected_hash.sum || actual_hash.xr != expected_hash.xr) {
                fprintf(stderr,
                        "ERROR: '%s' corrupted elements on '%s' (n=%zu, seed=%d)\n",
                        algos[a].name, case_label, n, seed_idx);
                free(scratch);
                exit(EXIT_FAILURE);
            }

            samples[a * (size_t)num_seeds + (size_t)seed_idx] = c;
        }
    }

    if (!stochastic) {
        for (size_t a = 0; a < algo_count; a++) {
            OpCounts first = samples[a * (size_t)num_seeds];
            for (int seed_idx = 1; seed_idx < num_seeds; seed_idx++) {
                samples[a * (size_t)num_seeds + (size_t)seed_idx] = first;
            }
        }
    }

    for (size_t a = 0; a < algo_count; a++) {
        medians_out[a] = stats_median_counts(samples + a * (size_t)num_seeds,
                                             (size_t)num_seeds);
    }

    free(scratch);
}

#endif