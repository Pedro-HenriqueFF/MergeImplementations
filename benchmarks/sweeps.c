#include "sweeps.h"
#include "stats.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>

#define ARRAY_LEN(arr) (sizeof(arr) / sizeof((arr)[0]))

typedef void (*SweepFillFn)(Elem *batch, size_t n, size_t batch_count,
                            RngState *rng, double param);
typedef bool (*SweepStochasticFn)(double param);

typedef struct {
    const char *name;
    const char *param_name;
    const char *description;
    const double *values;
    size_t value_count;
    SweepStochasticFn is_stochastic;
    SweepFillFn fill_fn;
} SweepSpec;

typedef struct {
    SweepFillFn fn;
    double param;
} SweepFillCtx;

static void sweep_batch_adapter(Elem *batch, size_t n, size_t batch_count,
                                RngState *rng, const void *ctx) {
    const SweepFillCtx *sctx = (const SweepFillCtx *)ctx;
    sctx->fn(batch, n, batch_count, rng, sctx->param);
}

/* 1. Nearly sorted with varying swap percentage */
static void fill_batch_swap_pct(Elem *batch, size_t n, size_t batch_count,
                                RngState *rng, double swap_pct) {
    long long raw = llround((swap_pct / 100.0) * (double)n);
    size_t swaps = (raw > 0) ? (size_t)raw : 0;

    for (size_t b = 0; b < batch_count; b++) {
        Elem *arr = batch + b * n;
        for (size_t i = 0; i < n; i++) {
            arr[i] = elem_make((int)i, (uint64_t)i);
        }
        if (n > 1) {
            for (size_t s = 0; s < swaps; s++) {
                size_t a = rng_bounded(rng, n);
                size_t c = rng_bounded(rng, n);
                Elem tmp = arr[a];
                arr[a] = arr[c];
                arr[c] = tmp;
            }
        }
        elem_stamp_orig_idx(arr, n);
    }
}

/* 2. Block-sorted (k-sorted) with varying block size k */
static void fill_batch_k_sorted(Elem *batch, size_t n, size_t batch_count,
                                RngState *rng, double k_val) {
    size_t k = (k_val >= 1.0) ? (size_t)llround(k_val) : 1;

    for (size_t b = 0; b < batch_count; b++) {
        Elem *arr = batch + b * n;
        for (size_t i = 0; i < n; i++) {
            arr[i] = elem_make((int)i, (uint64_t)i);
        }
        if (k <= 1) {
            continue;
        }
        for (size_t start = 0; start < n; start += k) {
            size_t end = (start + k < n) ? (start + k) : n;
            for (size_t i = end - 1; i > start; i--) {
                size_t j = start + rng_bounded(rng, i - start + 1);
                Elem tmp = arr[i];
                arr[i] = arr[j];
                arr[j] = tmp;
            }
        }
        elem_stamp_orig_idx(arr, n);
    }
}

/* 3. R strictly ascending runs with exponentially distributed (skewed) lengths */
static void fill_batch_skewed_runs(Elem *batch, size_t n, size_t batch_count,
                                   RngState *rng, double run_count_val) {
    if (n == 0) {
        return;
    }

    size_t r_count = (run_count_val >= 1.0) ? (size_t)llround(run_count_val) : 1;
    if (r_count > n) {
        r_count = n;
    }

    double *weights = malloc(r_count * sizeof(double));
    if (!weights) {
        fprintf(stderr, "Memory allocation failed in fill_batch_skewed_runs\n");
        exit(EXIT_FAILURE);
    }

    const size_t extra = n - r_count;

    for (size_t b = 0; b < batch_count; b++) {
        Elem *arr = batch + b * n;
        double total_w = 0.0;

        for (size_t r = 0; r < r_count; r++) {
            double u = (double)(rng_next_u64(rng) >> 11) * (1.0 / 9007199254740992.0);
            if (u < 1e-12) {
                u = 1e-12;
            }
            double w = -log(1.0 - u);
            weights[r] = w;
            total_w += w;
        }

        double cum_w = 0.0;
        size_t allocated_extra = 0;
        size_t pos = 0;

        for (size_t r = 0; r < r_count; r++) {
            cum_w += weights[r];
            size_t target_extra = (r + 1 == r_count)
                                      ? extra
                                      : (size_t)((cum_w / total_w) * (double)extra);
            if (target_extra < allocated_extra) {
                target_extra = allocated_extra;
            }
            if (target_extra > extra) {
                target_extra = extra;
            }

            size_t len = 1 + (target_extra - allocated_extra);
            allocated_extra = target_extra;

            /* Strictly increasing values spanning [0, n) so runs genuinely interleave */
            for (size_t i = 0; i < len; i++) {
                uint64_t lo = ((uint64_t)i * (uint64_t)n) / (uint64_t)len;
                uint64_t hi = ((uint64_t)(i + 1) * (uint64_t)n) / (uint64_t)len;
                uint64_t span = (hi > lo) ? (hi - lo) : 1;
                arr[pos + i] = elem_make((int)(lo + rng_bounded(rng, (size_t)span)), (uint64_t)(pos + i));
            }
            pos += len;
        }
    }

    free(weights);
}

/* 4. Uniform random integers with U distinct values */
static void fill_batch_unique_vals(Elem *batch, size_t n, size_t batch_count,
                                   RngState *rng, double unique_val) {
    size_t u = (unique_val >= 1.0) ? (size_t)llround(unique_val) : 1;

    for (size_t b = 0; b < batch_count; b++) {
        Elem *arr = batch + b * n;
        for (size_t i = 0; i < n; i++) {
            arr[i] = elem_make((int)rng_bounded(rng, u), (uint64_t)i);
        }
    }
}

/* 5. Sorted prefix + random unsorted tail (% of array) */
static void fill_batch_sorted_tail(Elem *batch, size_t n, size_t batch_count,
                                   RngState *rng, double tail_pct) {
    long long raw = llround((tail_pct / 100.0) * (double)n);
    size_t tail = (raw > 0) ? (size_t)raw : 0;
    if (tail > n) {
        tail = n;
    }
    size_t prefix = n - tail;

    for (size_t b = 0; b < batch_count; b++) {
        Elem *arr = batch + b * n;
        for (size_t i = 0; i < prefix; i++) {
            arr[i] = elem_make((int)i, (uint64_t)i);
        }
        for (size_t i = prefix; i < n; i++) {
            arr[i] = elem_make((int)rng_bounded(rng, n), (uint64_t)i);
        }
    }
}

/* 6. Uniform random input for MIN_RUN cutoff calibration */
static void fill_batch_minrun_random(Elem *batch, size_t n, size_t batch_count,
                                     RngState *rng, double min_run_val) {
    (void)min_run_val;
    fill_batch(batch, n, batch_count, DIST_RANDOM, rng);
}

#define DEFINE_MINRUN_WRAPPERS(K)                                                    \
    static void ps_minrun_##K(Elem *arr, size_t n) {                                 \
        mergesort_powersort_minrun_k(arr, n, (K));                                   \
    }                                                                                \
    static void ps_minrun_##K##_buf(Elem *arr, size_t n, Elem *buf) {                \
        mergesort_powersort_minrun_k_buf(arr, n, buf, (K));                          \
    }                                                                                \
    static void ps_trie_minrun_##K(Elem *arr, size_t n) {                            \
        mergesort_powersort_trie_minrun_k(arr, n, (K));                              \
    }                                                                                \
    static void ps_trie_minrun_##K##_buf(Elem *arr, size_t n, Elem *buf) {           \
        mergesort_powersort_trie_minrun_k_buf(arr, n, buf, (K));                     \
    }

DEFINE_MINRUN_WRAPPERS(8)
DEFINE_MINRUN_WRAPPERS(16)
DEFINE_MINRUN_WRAPPERS(24)
DEFINE_MINRUN_WRAPPERS(32)
DEFINE_MINRUN_WRAPPERS(48)
DEFINE_MINRUN_WRAPPERS(64)

static void resolve_sweep_algos(const SweepSpec *spec, double param_val,
                                const Algorithm *src, size_t count,
                                Algorithm *dst) {
    memcpy(dst, src, count * sizeof(Algorithm));
    if (strcmp(spec->name, "minrun") != 0) {
        return;
    }

    size_t k = (size_t)llround(param_val);
    sort_fn ps_fn = NULL;
    sort_buf_fn ps_buf = NULL;
    sort_fn trie_fn = NULL;
    sort_buf_fn trie_buf = NULL;

    switch (k) {
        case 8:  ps_fn = ps_minrun_8;  ps_buf = ps_minrun_8_buf;  trie_fn = ps_trie_minrun_8;  trie_buf = ps_trie_minrun_8_buf;  break;
        case 16: ps_fn = ps_minrun_16; ps_buf = ps_minrun_16_buf; trie_fn = ps_trie_minrun_16; trie_buf = ps_trie_minrun_16_buf; break;
        case 24: ps_fn = ps_minrun_24; ps_buf = ps_minrun_24_buf; trie_fn = ps_trie_minrun_24; trie_buf = ps_trie_minrun_24_buf; break;
        case 32: ps_fn = ps_minrun_32; ps_buf = ps_minrun_32_buf; trie_fn = ps_trie_minrun_32; trie_buf = ps_trie_minrun_32_buf; break;
        case 48: ps_fn = ps_minrun_48; ps_buf = ps_minrun_48_buf; trie_fn = ps_trie_minrun_48; trie_buf = ps_trie_minrun_48_buf; break;
        case 64: ps_fn = ps_minrun_64; ps_buf = ps_minrun_64_buf; trie_fn = ps_trie_minrun_64; trie_buf = ps_trie_minrun_64_buf; break;
        default: return;
    }

    for (size_t a = 0; a < count; a++) {
        if (strcmp(dst[a].name, "powersort_minrun") == 0) {
            dst[a].fn = ps_fn;
            dst[a].fn_buf = ps_buf;
        } else if (strcmp(dst[a].name, "powersort_trie_minrun") == 0) {
            dst[a].fn = trie_fn;
            dst[a].fn_buf = trie_buf;
        }
    }
}

static const double SWAP_PCT_VALS[] = {
    0.0, 0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 25.0, 50.0
};

static const double K_SORTED_VALS[] = {
    1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 4096, 16384
};

static const double SKEWED_RUNS_VALS[] = {
    2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 4096, 16384, 65536
};

static const double UNIQUE_VALS[] = {
    1, 2, 4, 8, 16, 64, 256, 1024, 16384, 262144
};

static const double SORTED_TAIL_VALS[] = {
    0.0, 0.1, 0.5, 1.0, 2.0, 5.0, 10.0, 25.0, 50.0, 75.0, 100.0
};

static const double MINRUN_VALS[] = {
    8, 16, 24, 32, 48, 64
};

static bool is_stochastic_gt_zero(double param) {
    return param > 0.0;
}

static bool is_stochastic_gt_one(double param) {
    return llround(param) > 1;
}

static bool is_stochastic_always(double param) {
    (void)param;
    return true;
}

static const SweepSpec SWEEPS[] = {
    {
        "swap_pct", "swap_pct",
        "Sorted array with random swaps (% of n)",
        SWAP_PCT_VALS, ARRAY_LEN(SWAP_PCT_VALS),
        is_stochastic_gt_zero, fill_batch_swap_pct
    },
    {
        "k_sorted", "block_k",
        "Locally shuffled blocks of size k",
        K_SORTED_VALS, ARRAY_LEN(K_SORTED_VALS),
        is_stochastic_gt_one, fill_batch_k_sorted
    },
    {
        "skewed_runs", "run_count",
        "R strictly ascending runs with exponential (unequal) lengths",
        SKEWED_RUNS_VALS, ARRAY_LEN(SKEWED_RUNS_VALS),
        is_stochastic_always, fill_batch_skewed_runs
    },
    {
        "unique_vals", "unique_count",
        "Uniform random values in [0, U)",
        UNIQUE_VALS, ARRAY_LEN(UNIQUE_VALS),
        is_stochastic_gt_one, fill_batch_unique_vals
    },
    {
        "sorted_tail", "tail_pct",
        "Sorted prefix followed by random unsorted tail (% of n)",
        SORTED_TAIL_VALS, ARRAY_LEN(SORTED_TAIL_VALS),
        is_stochastic_gt_zero, fill_batch_sorted_tail
    },
    {
        "minrun", "min_run",
        "MIN_RUN cutoff calibration on uniform random input",
        MINRUN_VALS, ARRAY_LEN(MINRUN_VALS),
        is_stochastic_always, fill_batch_minrun_random
    }
};

void sweeps_print_list(FILE *out) {
    fprintf(out, "Available sweeps (or 'all'):\n");
    for (size_t i = 0; i < ARRAY_LEN(SWEEPS); i++) {
        fprintf(out, "  %-13s (%s): %s [%zu points]\n",
                SWEEPS[i].name, SWEEPS[i].param_name,
                SWEEPS[i].description, SWEEPS[i].value_count);
    }
}

bool sweeps_is_valid_name(const char *name) {
    if (!name) {
        return false;
    }
    if (strcmp(name, "all") == 0) {
        return true;
    }
    for (size_t i = 0; i < ARRAY_LEN(SWEEPS); i++) {
        if (strcmp(SWEEPS[i].name, name) == 0) {
            return true;
        }
    }
    return false;
}

#ifndef COUNT_OPS
static void print_sweep_separator(size_t algo_count) {
    printf("----------------+--------+-------------------");
    for (size_t a = 1; a < algo_count; a++) {
        printf("+-------------------+----------");
    }
    printf("\n");
}

int sweeps_run(const Algorithm *algos, size_t algo_count,
               size_t base_idx, const char *sweep_name,
               size_t n, int num_seeds, size_t working_set_mb,
               AllocMode alloc_mode, const char *csv_path,
               const char *raw_csv_path) {
    const size_t working_set_bytes = working_set_mb * (size_t)1024 * (size_t)1024;
    const size_t batch_count = calc_batch_count(n, working_set_bytes);
    const size_t batch_elems = batch_count * n;

    FILE *csv_fp = NULL;
    if (csv_path) {
        csv_fp = csv_open_sweep(csv_path);
        if (!csv_fp) {
            return EXIT_FAILURE;
        }
    }

    FILE *raw_csv_fp = NULL;
    if (raw_csv_path) {
        raw_csv_fp = csv_open_sweep_raw(raw_csv_path);
        if (!raw_csv_fp) {
            csv_close(csv_fp);
            return EXIT_FAILURE;
        }
    }

    Elem *base_batch = alloc_aligned64(batch_elems * sizeof(Elem));
    Elem *work_batch = alloc_aligned64(batch_elems * sizeof(Elem));
    double *samples = malloc(algo_count * (size_t)num_seeds * sizeof(double));
    BenchStats *stats = malloc(algo_count * sizeof(BenchStats));
    Algorithm *point_algos = malloc(algo_count * sizeof(Algorithm));

    if (!base_batch || !work_batch || !samples || !stats || !point_algos) {
        fprintf(stderr, "Memory allocation failed for sweep (n=%zu, batch=%zu)\n",
                n, batch_count);
        free(base_batch);
        free(work_batch);
        free(samples);
        free(stats);
        free(point_algos);
        csv_close(csv_fp);
        csv_close(raw_csv_fp);
        return EXIT_FAILURE;
    }

    const char *alloc_name = alloc_mode_name(alloc_mode);
    printf("Parameter Sweep: %s | Elem: %s (%zu B) | n=%zu | Batch=%zu | Base: %s | Working set: %zu MB | Alloc: %s | Seeds: %d | Metric: median \xc2\xb1 IQR (ms)\n",
           sweep_name, ELEM_TYPE_NAME, sizeof(Elem), n, batch_count,
           algos[base_idx].name, working_set_mb, alloc_name, num_seeds);
    if (csv_path) {
        printf("Exporting sweep stats to: %s\n", csv_path);
    }
    if (raw_csv_path) {
        printf("Exporting raw sweep samples to: %s\n", raw_csv_path);
    }

    const bool run_all = (strcmp(sweep_name, "all") == 0);

    for (size_t sw = 0; sw < ARRAY_LEN(SWEEPS); sw++) {
        const SweepSpec *spec = &SWEEPS[sw];
        if (!run_all && strcmp(spec->name, sweep_name) != 0) {
            continue;
        }

        printf("\n=== %s: %s ===\n", spec->name, spec->description);
        printf("%-15s | %6s | %-17s ",
               spec->param_name, "Batch", algos[base_idx].name);
        for (size_t a = 0; a < algo_count; a++) {
            if (a == base_idx) {
                continue;
            }
            printf("| %-17s | %8s ", algos[a].name, "Speedup");
        }
        printf("\n");
        print_sweep_separator(algo_count);

        for (size_t p = 0; p < spec->value_count; p++) {
            double param_val = spec->values[p];
            SweepFillCtx ctx = { spec->fill_fn, param_val };

            char label[96];
            snprintf(label, sizeof(label), "%s(%s=%.6g)",
                     spec->name, spec->param_name, param_val);

            uint64_t case_id = (uint64_t)(10000 + sw * 256 + p);

            bool point_stochastic = spec->is_stochastic(param_val);

            resolve_sweep_algos(spec, param_val, algos, algo_count, point_algos);

            benchmark_run_case(point_algos, algo_count,
                               sweep_batch_adapter, &ctx,
                               point_stochastic, case_id, label,
                               n, batch_count,
                               base_batch, work_batch,
                               alloc_mode,
                               num_seeds, samples, stats);

            const double *base_samples = samples + base_idx * (size_t)num_seeds;
            double base_med = stats[base_idx].median_ms;

            printf("%15.6g | %6zu | %8.3f \xc2\xb1 %6.3f ",
                   param_val, batch_count,
                   base_med, stats[base_idx].iqr_ms);

            for (size_t a = 0; a < algo_count; a++) {
                const double *algo_samples = samples + a * (size_t)num_seeds;
                double speedup = (stats[a].median_ms > 0.0)
                                     ? (base_med / stats[a].median_ms)
                                     : 0.0;
                PairedSpeedup paired = stats_paired_speedup(base_samples,
                                                            algo_samples,
                                                            (size_t)num_seeds);

                if (csv_fp) {
                    csv_write_sweep_row(csv_fp,
                                        spec->name, spec->param_name, param_val,
                                        n, batch_count, working_set_mb,
                                        algos[a].name, algos[base_idx].name,
                                        &stats[a], speedup, &paired);
                }

                if (raw_csv_fp) {
                    for (int seed_idx = 0; seed_idx < num_seeds; seed_idx++) {
                        csv_write_sweep_raw_row(raw_csv_fp,
                                                spec->name, spec->param_name, param_val,
                                                n, batch_count, working_set_mb,
                                                alloc_name, algos[a].name,
                                                seed_idx, algo_samples[seed_idx]);
                    }
                }

                if (a == base_idx) {
                    continue;
                }
                printf("| %8.3f \xc2\xb1 %6.3f | %7.2fx ",
                       stats[a].median_ms, stats[a].iqr_ms, paired.median);
            }
            printf("\n");
            fflush(stdout);
        }

        print_sweep_separator(algo_count);
    }

    free(base_batch);
    free(work_batch);
    free(samples);
    free(stats);
    free(point_algos);
    csv_close(csv_fp);
    csv_close(raw_csv_fp);
    return EXIT_SUCCESS;
}

#else
static void print_sweep_count_separator(void) {
    printf("----------------+-----------------------+-----------------------+-----------------------+-----------------------+-----------+-----------\n");
}

int sweeps_run(const Algorithm *algos, size_t algo_count,
               size_t base_idx, const char *sweep_name,
               size_t n, int num_seeds, size_t working_set_mb,
               AllocMode alloc_mode, const char *csv_path,
               const char *raw_csv_path) {
    (void)base_idx;
    (void)working_set_mb;

    FILE *csv_fp = NULL;
    if (csv_path) {
        csv_fp = csv_open_sweep_counts(csv_path);
        if (!csv_fp) {
            return EXIT_FAILURE;
        }
    }

    FILE *raw_csv_fp = NULL;
    if (raw_csv_path) {
        raw_csv_fp = csv_open_sweep_counts_raw(raw_csv_path);
        if (!raw_csv_fp) {
            csv_close(csv_fp);
            return EXIT_FAILURE;
        }
    }

    Elem *base_arr = alloc_aligned64(n * sizeof(Elem));
    Elem *work_arr = alloc_aligned64(n * sizeof(Elem));
    OpCounts *samples = malloc(algo_count * (size_t)num_seeds * sizeof(OpCounts));
    OpCounts *medians = malloc(algo_count * sizeof(OpCounts));
    Algorithm *point_algos = malloc(algo_count * sizeof(Algorithm));
    if (!base_arr || !work_arr || !samples || !medians || !point_algos) {
        fprintf(stderr, "Memory allocation failed for sweep op-count (n=%zu)\n", n);
        free(base_arr);
        free(work_arr);
        free(samples);
        free(medians);
        free(point_algos);
        csv_close(csv_fp);
        csv_close(raw_csv_fp);
        return EXIT_FAILURE;
    }

    printf("Parameter Sweep (Op Counts): %s | Elem: %s (%zu B) | n=%zu | Seeds: %d | Alloc: %s | Metric: median across seeds\n",
           sweep_name, ELEM_TYPE_NAME, sizeof(Elem), n, num_seeds, alloc_mode_name(alloc_mode));
    if (csv_path) {
        printf("Exporting sweep op counts to: %s\n", csv_path);
    }
    if (raw_csv_path) {
        printf("Exporting raw sweep op counts to: %s\n", raw_csv_path);
    }

    const bool run_all = (strcmp(sweep_name, "all") == 0);
    const double dn = (n > 0) ? (double)n : 1.0;

    for (size_t sw = 0; sw < ARRAY_LEN(SWEEPS); sw++) {
        const SweepSpec *spec = &SWEEPS[sw];
        if (!run_all && strcmp(spec->name, sweep_name) != 0) {
            continue;
        }

        printf("\n=== %s: %s ===\n", spec->name, spec->description);
        printf("%-15s | %-21s | %21s | %21s | %21s | %9s | %9s\n",
               spec->param_name, "Algorithm",
               "Comparisons ( /n )", "Moves ( /n )", "Merge Cost ( /n )",
               "Merges", "Runs");
        print_sweep_count_separator();

        for (size_t p = 0; p < spec->value_count; p++) {
            double param_val = spec->values[p];
            SweepFillCtx ctx = {spec->fill_fn, param_val};

            char label[96];
            snprintf(label, sizeof(label), "%s(%s=%.6g)",
                     spec->name, spec->param_name, param_val);

            uint64_t case_id = (uint64_t)(10000 + sw * 256 + p);
            bool point_stochastic = spec->is_stochastic(param_val);

            resolve_sweep_algos(spec, param_val, algos, algo_count, point_algos);

            benchmark_count_case(point_algos, algo_count,
                                 sweep_batch_adapter, &ctx,
                                 point_stochastic, case_id, label,
                                 n, base_arr, work_arr,
                                 alloc_mode,
                                 num_seeds, samples, medians);

            for (size_t a = 0; a < algo_count; a++) {
                const OpCounts *m = &medians[a];
                if (a == 0) {
                    printf("%15.6g ", param_val);
                } else {
                    printf("%15s ", "");
                }
                printf("| %-21s | %12" PRIu64 " (%6.2f) | %12" PRIu64 " (%6.2f) | %12" PRIu64 " (%6.2f) | %9" PRIu64 " | %9" PRIu64 "\n",
                       algos[a].name,
                       m->comparisons, (double)m->comparisons / dn,
                       m->moves, (double)m->moves / dn,
                       m->merge_cost, (double)m->merge_cost / dn,
                       m->merges, m->runs);

                if (csv_fp) {
                    csv_write_sweep_count_row(csv_fp, spec->name, spec->param_name,
                                              param_val, n, (size_t)num_seeds,
                                              algos[a].name, m);
                }
                if (raw_csv_fp) {
                    const OpCounts *algo_samples = samples + a * (size_t)num_seeds;
                    for (int seed_idx = 0; seed_idx < num_seeds; seed_idx++) {
                        csv_write_sweep_count_raw_row(raw_csv_fp, spec->name,
                                                      spec->param_name, param_val,
                                                      n, algos[a].name, seed_idx,
                                                      &algo_samples[seed_idx]);
                    }
                }
            }
            print_sweep_count_separator();
            fflush(stdout);
        }
    }

    free(base_arr);
    free(work_arr);
    free(samples);
    free(medians);
    free(point_algos);
    csv_close(csv_fp);
    csv_close(raw_csv_fp);
    return EXIT_SUCCESS;
}

#endif /* COUNT_OPS */