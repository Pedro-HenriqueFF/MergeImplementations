#ifndef BENCH_HARNESS_H
#define BENCH_HARNESS_H

#include "datasets.h"
#include "mergesort.h"
#include "stats.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *name;
    sort_fn fn;
} Algorithm;

typedef void (*BatchFillFn)(int *batch, size_t n, size_t batch_count,
                            RngState *rng, const void *ctx);

double now_ms(void);
size_t calc_batch_count(size_t n, size_t working_set_bytes);

void benchmark_run_case(const Algorithm *algos, size_t algo_count,
                        BatchFillFn fill_fn, const void *fill_ctx,
                        bool stochastic, uint64_t case_id,
                        const char *case_label,
                        size_t n, size_t batch_count,
                        int *base_batch, int *work_batch,
                        int num_seeds, double *samples,
                        BenchStats *stats_out);

#endif