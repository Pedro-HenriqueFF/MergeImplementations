#ifndef BENCH_HARNESS_H
#define BENCH_HARNESS_H

#include "datasets.h"
#include "mergesort.h"
#include "stats.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    ALLOC_MODE_PREALLOC = 0,
    ALLOC_MODE_INTERNAL = 1
} AllocMode;

typedef struct {
    const char *name;
    sort_fn fn;
    sort_buf_fn fn_buf;
} Algorithm;

typedef void (*BatchFillFn)(Elem *batch, size_t n, size_t batch_count,
                            RngState *rng, const void *ctx);

const char *alloc_mode_name(AllocMode mode);
void *alloc_aligned64(size_t bytes);
size_t calc_batch_count(size_t n, size_t working_set_bytes);

#ifdef COUNT_OPS
void benchmark_count_case(const Algorithm *algos, size_t algo_count,
                          BatchFillFn fill_fn, const void *fill_ctx,
                          bool stochastic, uint64_t case_id,
                          const char *case_label,
                          size_t n,
                          Elem *base_arr, Elem *work_arr,
                          AllocMode alloc_mode,
                          int num_seeds, OpCounts *samples,
                          OpCounts *medians_out);
#else
void benchmark_run_case(const Algorithm *algos, size_t algo_count,
                        BatchFillFn fill_fn, const void *fill_ctx,
                        bool stochastic, uint64_t case_id,
                        const char *case_label,
                        size_t n, size_t batch_count,
                        Elem *base_batch, Elem *work_batch,
                        AllocMode alloc_mode,
                        int num_seeds, double *samples,
                        BenchStats *stats_out);
#endif

#endif