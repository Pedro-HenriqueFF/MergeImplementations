#ifndef BENCH_STATS_H
#define BENCH_STATS_H

#include "op_counts.h"
#include <stddef.h>
#include <stdio.h>

typedef struct {
    double mean_ms;
    double median_ms;
    double stddev_ms;
    double q1_ms;
    double q3_ms;
    double iqr_ms;
    double min_ms;
    double max_ms;
    size_t count;
} BenchStats;

typedef struct {
    double median;
    double iqr;
} PairedSpeedup;

BenchStats stats_compute(const double *samples, size_t count);
PairedSpeedup stats_paired_speedup(const double *base_samples,
                                   const double *algo_samples,
                                   size_t count);
OpCounts stats_median_counts(const OpCounts *samples, size_t count);

FILE *csv_open(const char *path);
void csv_write_row(FILE *fp,
                   const char *dataset,
                   size_t n,
                   size_t batch_count,
                   size_t working_set_mb,
                   const char *algo_name,
                   const char *base_name,
                   const BenchStats *stats,
                   double speedup_median,
                   const PairedSpeedup *paired_speedup);

FILE *csv_open_sweep(const char *path);
void csv_write_sweep_row(FILE *fp,
                         const char *sweep_name,
                         const char *param_name,
                         double param_value,
                         size_t n,
                         size_t batch_count,
                         size_t working_set_mb,
                         const char *algo_name,
                         const char *base_name,
                         const BenchStats *stats,
                         double speedup_median,
                         const PairedSpeedup *paired_speedup);

FILE *csv_open_raw(const char *path);
void csv_write_raw_row(FILE *fp,
                       const char *dataset,
                       size_t n,
                       size_t batch_count,
                       size_t working_set_mb,
                       const char *alloc_mode,
                       const char *algo_name,
                       int seed_idx,
                       double time_ms);

FILE *csv_open_sweep_raw(const char *path);
void csv_write_sweep_raw_row(FILE *fp,
                             const char *sweep_name,
                             const char *param_name,
                             double param_value,
                             size_t n,
                             size_t batch_count,
                             size_t working_set_mb,
                             const char *alloc_mode,
                             const char *algo_name,
                             int seed_idx,
                             double time_ms);

FILE *csv_open_counts(const char *path);
void csv_write_count_row(FILE *fp,
                         const char *dataset,
                         size_t n,
                         size_t seeds,
                         const char *algo_name,
                         const OpCounts *counts);

FILE *csv_open_sweep_counts(const char *path);
void csv_write_sweep_count_row(FILE *fp,
                               const char *sweep_name,
                               const char *param_name,
                               double param_value,
                               size_t n,
                               size_t seeds,
                               const char *algo_name,
                               const OpCounts *counts);

FILE *csv_open_counts_raw(const char *path);
void csv_write_count_raw_row(FILE *fp,
                             const char *dataset,
                             size_t n,
                             const char *algo_name,
                             int seed_idx,
                             const OpCounts *counts);

FILE *csv_open_sweep_counts_raw(const char *path);
void csv_write_sweep_count_raw_row(FILE *fp,
                                   const char *sweep_name,
                                   const char *param_name,
                                   double param_value,
                                   size_t n,
                                   const char *algo_name,
                                   int seed_idx,
                                   const OpCounts *counts);

void csv_close(FILE *fp);

#endif