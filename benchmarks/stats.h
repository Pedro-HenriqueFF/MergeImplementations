#ifndef BENCH_STATS_H
#define BENCH_STATS_H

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

BenchStats stats_compute(const double *samples, size_t count);

FILE *csv_open(const char *path);
void csv_write_row(FILE *fp,
                   const char *dataset,
                   size_t n,
                   size_t batch_count,
                   size_t working_set_mb,
                   const char *algo_name,
                   const char *base_name,
                   const BenchStats *stats,
                   double speedup_median);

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
                         double speedup_median);

void csv_close(FILE *fp);

#endif