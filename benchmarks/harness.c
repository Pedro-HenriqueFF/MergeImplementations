#define _POSIX_C_SOURCE 200809L

#include "harness.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BASE_SEED UINT64_C(2000)

double now_ms(void) {
#if defined(CLOCK_MONOTONIC)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
#else
    return ((double)clock() / (double)CLOCKS_PER_SEC) * 1000.0;
#endif
}

size_t calc_batch_count(size_t n, size_t working_set_bytes) {
    size_t arr_bytes = n * sizeof(int);
    if (arr_bytes == 0 || working_set_bytes <= arr_bytes) {
        return 1;
    }
    return (working_set_bytes + arr_bytes - 1) / arr_bytes;
}

void benchmark_run_case(const Algorithm *algos, size_t algo_count,
                        BatchFillFn fill_fn, const void *fill_ctx,
                        bool stochastic, uint64_t case_id,
                        const char *case_label,
                        size_t n, size_t batch_count,
                        int *base_batch, int *work_batch,
                        int num_seeds, double *samples,
                        BenchStats *stats_out) {
    const size_t batch_bytes = batch_count * n * sizeof(int);

    if (!stochastic) {
        RngState det_rng;
        rng_seed(&det_rng, BASE_SEED ^ (case_id << 16));
        fill_fn(base_batch, n, batch_count, &det_rng, fill_ctx);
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
            algos[a].fn(work_batch, n);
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
        }

        /* Interleave algorithms and rotate starting order across seeds */
        for (size_t step = 0; step < algo_count; step++) {
            size_t a = (step + (size_t)seed_idx) % algo_count;

            memcpy(work_batch, base_batch, batch_bytes);

            double start = now_ms();
            for (size_t b = 0; b < batch_count; b++) {
                algos[a].fn(work_batch + b * n, n);
            }
            double end = now_ms();

            for (size_t b = 0; b < batch_count; b++) {
                if (!is_sorted(work_batch + b * n, n)) {
                    fprintf(stderr,
                            "ERROR: '%s' failed to sort '%s' (n=%zu, seed=%d, batch=%zu)\n",
                            algos[a].name, case_label, n, seed_idx, b);
                    exit(EXIT_FAILURE);
                }
            }

            samples[a * (size_t)num_seeds + (size_t)seed_idx] =
                (end - start) / (double)batch_count;
        }
    }

    for (size_t a = 0; a < algo_count; a++) {
        stats_out[a] = stats_compute(samples + a * (size_t)num_seeds, (size_t)num_seeds);
    }
}