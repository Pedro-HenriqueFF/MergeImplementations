#include "stats.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

/* Linear interpolation matching numpy.percentile's default method. */
static double percentile_sorted(const double *sorted, size_t n, double p) {
    if (n == 0) {
        return 0.0;
    }
    if (n == 1) {
        return sorted[0];
    }

    double idx = p * (double)(n - 1);
    size_t lo = (size_t)idx;
    size_t hi = (lo + 1 < n) ? (lo + 1) : lo;
    double frac = idx - (double)lo;
    return sorted[lo] + frac * (sorted[hi] - sorted[lo]);
}

BenchStats stats_compute(const double *samples, size_t count) {
    BenchStats s;
    memset(&s, 0, sizeof(s));

    if (!samples || count == 0) {
        return s;
    }

    double *sorted = malloc(count * sizeof(double));
    if (!sorted) {
        fprintf(stderr, "Memory allocation failed in stats_compute\n");
        exit(EXIT_FAILURE);
    }

    memcpy(sorted, samples, count * sizeof(double));
    qsort(sorted, count, sizeof(double), cmp_double);

    s.count = count;
    s.min_ms = sorted[0];
    s.max_ms = sorted[count - 1];
    s.q1_ms = percentile_sorted(sorted, count, 0.25);
    s.median_ms = percentile_sorted(sorted, count, 0.50);
    s.q3_ms = percentile_sorted(sorted, count, 0.75);
    s.iqr_ms = s.q3_ms - s.q1_ms;

    double sum = 0.0;
    for (size_t i = 0; i < count; i++) {
        sum += sorted[i];
    }
    s.mean_ms = sum / (double)count;

    if (count > 1) {
        double sum_sq = 0.0;
        for (size_t i = 0; i < count; i++) {
            double diff = sorted[i] - s.mean_ms;
            sum_sq += diff * diff;
        }
        s.stddev_ms = sqrt(sum_sq / (double)(count - 1));
    }

    free(sorted);
    return s;
}

PairedSpeedup stats_paired_speedup(const double *base_samples,
                                   const double *algo_samples,
                                   size_t count) {
    PairedSpeedup ps = { 0.0, 0.0 };
    if (!base_samples || !algo_samples || count == 0) {
        return ps;
    }

    double *ratios = malloc(count * sizeof(double));
    if (!ratios) {
        fprintf(stderr, "Memory allocation failed in stats_paired_speedup\n");
        exit(EXIT_FAILURE);
    }

    for (size_t i = 0; i < count; i++) {
        ratios[i] = (algo_samples[i] > 0.0)
                        ? (base_samples[i] / algo_samples[i])
                        : 0.0;
    }

    qsort(ratios, count, sizeof(double), cmp_double);

    double q1 = percentile_sorted(ratios, count, 0.25);
    double med = percentile_sorted(ratios, count, 0.50);
    double q3 = percentile_sorted(ratios, count, 0.75);

    free(ratios);

    ps.median = med;
    ps.iqr = q3 - q1;
    return ps;
}

FILE *csv_open(const char *path) {
    FILE *fp = fopen(path, "w");
    if (!fp) {
        perror(path);
        return NULL;
    }

    fprintf(fp,
            "dataset,n,batch,seeds,working_set_mb,algorithm,base_algorithm,"
            "mean_ms,median_ms,stddev_ms,iqr_ms,q1_ms,q3_ms,min_ms,max_ms,"
            "speedup_median,paired_speedup_median,paired_speedup_iqr\n");
    fflush(fp);
    return fp;
}

void csv_write_row(FILE *fp,
                   const char *dataset,
                   size_t n,
                   size_t batch_count,
                   size_t working_set_mb,
                   const char *algo_name,
                   const char *base_name,
                   const BenchStats *stats,
                   double speedup_median,
                   const PairedSpeedup *paired_speedup) {
    if (!fp || !stats || !paired_speedup) {
        return;
    }

    fprintf(fp,
            "%s,%zu,%zu,%zu,%zu,%s,%s,"
            "%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
            dataset,
            n,
            batch_count,
            stats->count,
            working_set_mb,
            algo_name,
            base_name,
            stats->mean_ms,
            stats->median_ms,
            stats->stddev_ms,
            stats->iqr_ms,
            stats->q1_ms,
            stats->q3_ms,
            stats->min_ms,
            stats->max_ms,
            speedup_median,
            paired_speedup->median,
            paired_speedup->iqr);
    fflush(fp);
}

FILE *csv_open_sweep(const char *path) {
    FILE *fp = fopen(path, "w");
    if (!fp) {
        perror(path);
        return NULL;
    }

    fprintf(fp,
            "sweep,param_name,param_value,n,batch,seeds,working_set_mb,"
            "algorithm,base_algorithm,"
            "mean_ms,median_ms,stddev_ms,iqr_ms,q1_ms,q3_ms,min_ms,max_ms,"
            "speedup_median,paired_speedup_median,paired_speedup_iqr\n");
    fflush(fp);
    return fp;
}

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
                         const PairedSpeedup *paired_speedup) {
    if (!fp || !stats || !paired_speedup) {
        return;
    }

    fprintf(fp,
            "%s,%s,%.6g,%zu,%zu,%zu,%zu,%s,%s,"
            "%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
            sweep_name,
            param_name,
            param_value,
            n,
            batch_count,
            stats->count,
            working_set_mb,
            algo_name,
            base_name,
            stats->mean_ms,
            stats->median_ms,
            stats->stddev_ms,
            stats->iqr_ms,
            stats->q1_ms,
            stats->q3_ms,
            stats->min_ms,
            stats->max_ms,
            speedup_median,
            paired_speedup->median,
            paired_speedup->iqr);
    fflush(fp);
}

FILE *csv_open_raw(const char *path) {
    FILE *fp = fopen(path, "w");
    if (!fp) {
        perror(path);
        return NULL;
    }

    fprintf(fp,
            "dataset,n,batch,working_set_mb,alloc_mode,algorithm,seed_idx,time_ms\n");
    fflush(fp);
    return fp;
}

void csv_write_raw_row(FILE *fp,
                       const char *dataset,
                       size_t n,
                       size_t batch_count,
                       size_t working_set_mb,
                       const char *alloc_mode,
                       const char *algo_name,
                       int seed_idx,
                       double time_ms) {
    if (!fp) {
        return;
    }

    fprintf(fp, "%s,%zu,%zu,%zu,%s,%s,%d,%.6f\n",
            dataset, n, batch_count, working_set_mb,
            alloc_mode, algo_name, seed_idx, time_ms);
    fflush(fp);
}

FILE *csv_open_sweep_raw(const char *path) {
    FILE *fp = fopen(path, "w");
    if (!fp) {
        perror(path);
        return NULL;
    }

    fprintf(fp,
            "sweep,param_name,param_value,n,batch,working_set_mb,alloc_mode,"
            "algorithm,seed_idx,time_ms\n");
    fflush(fp);
    return fp;
}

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
                             double time_ms) {
    if (!fp) {
        return;
    }

    fprintf(fp, "%s,%s,%.6g,%zu,%zu,%zu,%s,%s,%d,%.6f\n",
            sweep_name, param_name, param_value,
            n, batch_count, working_set_mb,
            alloc_mode, algo_name, seed_idx, time_ms);
    fflush(fp);
}

void csv_close(FILE *fp) {
    if (fp) {
        fclose(fp);
    }
}