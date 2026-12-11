#include "datasets.h"
#include "harness.h"
#include "mergesort.h"
#include "stats.h"
#include "sweeps.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>

#define ARRAY_LEN(arr)         (sizeof(arr) / sizeof((arr)[0]))
#define DEFAULT_NUM_SEEDS      5
#define DEFAULT_WORKING_SET_MB 128
#define DEFAULT_MAX_MEM_MB     2048
#define DEFAULT_SWEEP_N        1000000
#define MAX_CUSTOM_SIZES       32

static const size_t DEFAULT_SIZES[] = {
    64, 256, 1024, 4096,
    10000, 100000, 500000, 1000000, 2000000,
    8000000, 16000000, 32000000
};

typedef struct {
    const char *base_name;
    const char *algos_csv;
    const char *sizes_csv;
    int num_seeds;
    size_t working_set_mb;
    size_t max_mem_mb;
    AllocMode alloc_mode;
    const char *csv_path;
    const char *raw_csv_path;
    const char *sweep_name;
    size_t sweep_n;
} BenchConfig;

static void dataset_batch_adapter(Elem *batch, size_t n, size_t batch_count,
                                  RngState *rng, const void *ctx) {
    Distribution dist = *(const Distribution *)ctx;
    fill_batch(batch, n, batch_count, dist, rng);
}

static int find_algorithm_len(const Algorithm *algos, size_t count,
                              const char *name, size_t len) {
    for (size_t i = 0; i < count; i++) {
        if (strlen(algos[i].name) == len && strncmp(algos[i].name, name, len) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static int find_algorithm(const Algorithm *algos, size_t count, const char *name) {
    return find_algorithm_len(algos, count, name, strlen(name));
}

static bool parse_positive_long(const char *str, long *out) {
    errno = 0;
    char *end = NULL;
    long val = strtol(str, &end, 10);
    if (errno != 0 || end == str || *end != '\0' || val <= 0) {
        return false;
    }
    *out = val;
    return true;
}

static void print_usage(const char *prog, const Algorithm *algos, size_t algo_count) {
    fprintf(stderr,
            "Usage: %s [base_algo] [num_seeds] [working_set_mb]\n"
            "       %s [--algos <a,b,c>] [--base <algo>] [--sizes <n1,n2,...>] [--seeds <N>] [--ws <MB>] [--max-mem <MB>] [--alloc-mode <prealloc|internal>] [--csv <path>] [--raw-csv <path>]\n"
            "       %s --sweep <name|all> [--n <size>] [--algos <a,b,c>] [--base <algo>] [--seeds <N>] [--ws <MB>] [--alloc-mode <prealloc|internal>] [--csv <path>] [--raw-csv <path>]\n"
            "       %s --list-sweeps\n"
            "Available algorithms:",
            prog, prog, prog, prog);
    for (size_t a = 0; a < algo_count; a++) {
        fprintf(stderr, " %s", algos[a].name);
    }
    fprintf(stderr, "\n");
}

static bool select_algorithms(const Algorithm *all_algos, size_t all_count,
                              const char *algos_csv,
                              Algorithm *out_algos, size_t *out_count) {
    if (!algos_csv) {
        memcpy(out_algos, all_algos, all_count * sizeof(Algorithm));
        *out_count = all_count;
        return true;
    }

    size_t selected = 0;
    const char *p = algos_csv;

    while (1) {
        const char *comma = strchr(p, ',');
        size_t tok_len = comma ? (size_t)(comma - p) : strlen(p);

        if (tok_len == 0) {
            fprintf(stderr, "Empty algorithm name in --algos '%s'\n", algos_csv);
            return false;
        }

        int idx = find_algorithm_len(all_algos, all_count, p, tok_len);
        if (idx < 0) {
            fprintf(stderr, "Unknown algorithm in --algos: '%.*s'\n",
                    (int)tok_len, p);
            return false;
        }

        if (find_algorithm(out_algos, selected, all_algos[idx].name) >= 0) {
            fprintf(stderr, "Duplicate algorithm in --algos: '%s'\n",
                    all_algos[idx].name);
            return false;
        }

        out_algos[selected++] = all_algos[idx];

        if (!comma) {
            break;
        }
        p = comma + 1;
    }

    *out_count = selected;
    return selected > 0;
}

static bool parse_sizes_csv(const char *sizes_csv,
                            size_t *out_sizes, size_t *out_count) {
    if (!sizes_csv) {
        size_t def_count = ARRAY_LEN(DEFAULT_SIZES);
        memcpy(out_sizes, DEFAULT_SIZES, def_count * sizeof(size_t));
        *out_count = def_count;
        return true;
    }

    size_t count = 0;
    const char *p = sizes_csv;
    while (1) {
        if (count >= MAX_CUSTOM_SIZES) {
            fprintf(stderr, "Too many sizes in --sizes (max %d)\n", MAX_CUSTOM_SIZES);
            return false;
        }
        const char *comma = strchr(p, ',');
        size_t tok_len = comma ? (size_t)(comma - p) : strlen(p);
        if (tok_len == 0 || tok_len >= 32) {
            fprintf(stderr, "Invalid size token in --sizes '%s'\n", sizes_csv);
            return false;
        }

        char buf[32];
        memcpy(buf, p, tok_len);
        buf[tok_len] = '\0';

        long parsed = 0;
        if (!parse_positive_long(buf, &parsed)) {
            fprintf(stderr, "Invalid size in --sizes: '%s'\n", buf);
            return false;
        }

        out_sizes[count++] = (size_t)parsed;
        if (!comma) {
            break;
        }
        p = comma + 1;
    }

    *out_count = count;
    return count > 0;
}

/* Estimates peak heap usage for base_batch + work_batch + scratch + interleaved tmp. */
static uint64_t estimate_peak_bytes(size_t n, size_t batch_count) {
    uint64_t elems = (uint64_t)2 * (uint64_t)batch_count * (uint64_t)n
                   + (uint64_t)(n / 2)
                   + (uint64_t)n;
    return elems * (uint64_t)sizeof(Elem);
}

static bool parse_args(int argc, char *argv[],
                       const Algorithm *all_algos, size_t all_count,
                       BenchConfig *cfg) {
    cfg->base_name = NULL;
    cfg->algos_csv = NULL;
    cfg->sizes_csv = NULL;
    cfg->num_seeds = DEFAULT_NUM_SEEDS;
    cfg->working_set_mb = DEFAULT_WORKING_SET_MB;
    cfg->max_mem_mb = DEFAULT_MAX_MEM_MB;
    cfg->alloc_mode = ALLOC_MODE_PREALLOC;
    cfg->csv_path = NULL;
    cfg->raw_csv_path = NULL;
    cfg->sweep_name = NULL;
    cfg->sweep_n = DEFAULT_SWEEP_N;

    int pos_idx = 0;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            print_usage(argv[0], all_algos, all_count);
            exit(EXIT_SUCCESS);
        } else if (strcmp(arg, "--list-sweeps") == 0) {
            sweeps_print_list(stdout);
            exit(EXIT_SUCCESS);
        } else if (strcmp(arg, "--algos") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for --algos\n");
                return false;
            }
            cfg->algos_csv = argv[++i];
        } else if (strcmp(arg, "-b") == 0 || strcmp(arg, "--base") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for %s\n", arg);
                return false;
            }
            cfg->base_name = argv[++i];
        } else if (strcmp(arg, "-s") == 0 || strcmp(arg, "--seeds") == 0) {
            long parsed = 0;
            if (i + 1 >= argc || !parse_positive_long(argv[++i], &parsed)) {
                fprintf(stderr, "Invalid value for %s\n", arg);
                return false;
            }
            cfg->num_seeds = (int)parsed;
        } else if (strcmp(arg, "-w") == 0 || strcmp(arg, "--ws") == 0) {
            long parsed = 0;
            if (i + 1 >= argc || !parse_positive_long(argv[++i], &parsed)) {
                fprintf(stderr, "Invalid value for %s\n", arg);
                return false;
            }
            cfg->working_set_mb = (size_t)parsed;
        } else if (strcmp(arg, "--alloc-mode") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for --alloc-mode (expected 'prealloc' or 'internal')\n");
                return false;
            }
            const char *mode = argv[++i];
            if (strcmp(mode, "prealloc") == 0) {
                cfg->alloc_mode = ALLOC_MODE_PREALLOC;
            } else if (strcmp(mode, "internal") == 0) {
                cfg->alloc_mode = ALLOC_MODE_INTERNAL;
            } else {
                fprintf(stderr, "Invalid --alloc-mode: '%s' (expected 'prealloc' or 'internal')\n",
                        mode);
                return false;
            }
        } else if (strcmp(arg, "-o") == 0 || strcmp(arg, "--csv") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing path for %s\n", arg);
                return false;
            }
            cfg->csv_path = argv[++i];
        } else if (strcmp(arg, "--raw-csv") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing path for --raw-csv\n");
                return false;
            }
            cfg->raw_csv_path = argv[++i];
        } else if (strcmp(arg, "--sweep") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing sweep name for --sweep\n");
                return false;
            }
            const char *name = argv[++i];
            if (!sweeps_is_valid_name(name)) {
                fprintf(stderr, "Unknown sweep: '%s'\n", name);
                sweeps_print_list(stderr);
                return false;
            }
            cfg->sweep_name = name;
        } else if (strcmp(arg, "--n") == 0) {
            long parsed = 0;
            if (i + 1 >= argc || !parse_positive_long(argv[++i], &parsed)) {
                fprintf(stderr, "Invalid value for --n\n");
                return false;
            }
            cfg->sweep_n = (size_t)parsed;
        } else if (strcmp(arg, "--n") == 0) {
            long parsed = 0;
            if (i + 1 >= argc || !parse_positive_long(argv[++i], &parsed)) {
                fprintf(stderr, "Invalid value for --n\n");
                return false;
            }
            cfg->sweep_n = (size_t)parsed;
        } else if (strcmp(arg, "--sizes") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for --sizes\n");
                return false;
            }
            cfg->sizes_csv = argv[++i];
        } else if (strcmp(arg, "--max-mem") == 0) {
            long parsed = 0;
            if (i + 1 >= argc || !parse_positive_long(argv[++i], &parsed)) {
                fprintf(stderr, "Invalid value for --max-mem\n");
                return false;
            }
            cfg->max_mem_mb = (size_t)parsed;
        } else if (arg[0] == '-') {
            fprintf(stderr, "Unknown option: '%s'\n", arg);
            return false;
        } else {
            if (pos_idx == 0) {
                cfg->base_name = arg;
            } else if (pos_idx == 1) {
                long parsed = 0;
                if (!parse_positive_long(arg, &parsed)) {
                    fprintf(stderr, "Invalid num_seeds: '%s'\n", arg);
                    return false;
                }
                cfg->num_seeds = (int)parsed;
            } else if (pos_idx == 2) {
                long parsed = 0;
                if (!parse_positive_long(arg, &parsed)) {
                    fprintf(stderr, "Invalid working_set_mb: '%s'\n", arg);
                    return false;
                }
                cfg->working_set_mb = (size_t)parsed;
            } else {
                fprintf(stderr, "Unexpected positional argument: '%s'\n", arg);
                return false;
            }
            pos_idx++;
        }
    }

    return true;
}

#ifndef COUNT_OPS
static void print_separator(size_t algo_count) {
    printf("----------------+-----------+---------+-------------------");
    for (size_t a = 1; a < algo_count; a++) {
        printf("+-------------------+----------");
    }
    printf("\n");
}

static void print_time_cell(double med, double iqr) {
    if (med < 1.0 && iqr < 10.0) {
        printf("%8.5f \xc2\xb1 %6.4f ", med, iqr);
    } else {
        printf("%8.3f \xc2\xb1 %6.3f ", med, iqr);
    }
}

static int run_standard_suite(const Algorithm *algos, size_t algo_count,
                              size_t base_idx, const BenchConfig *cfg) {
    FILE *csv_fp = NULL;
    if (cfg->csv_path) {
        csv_fp = csv_open(cfg->csv_path);
        if (!csv_fp) {
            return EXIT_FAILURE;
        }
    }

    FILE *raw_csv_fp = NULL;
    if (cfg->raw_csv_path) {
        raw_csv_fp = csv_open_raw(cfg->raw_csv_path);
        if (!raw_csv_fp) {
            csv_close(csv_fp);
            return EXIT_FAILURE;
        }
    }

    const size_t working_set_bytes = cfg->working_set_mb * (size_t)1024 * (size_t)1024;

    const DatasetSpec datasets[] = {
        {"Random",        DIST_RANDOM},
        {"Sorted",        DIST_SORTED},
        {"Nearly Sorted", DIST_NEARLY_SORTED},
        {"Reversed",      DIST_REVERSED},
        {"Few Unique",    DIST_FEW_UNIQUE},
        {"All Equal",     DIST_ALL_EQUAL},
        {"Sorted + Tail", DIST_SORTED_TAIL},
        {"Sawtooth",      DIST_SAWTOOTH},
        {"Organ Pipe",    DIST_ORGAN_PIPE},
        {"Rotated",       DIST_ROTATED},
        {"k-Sorted",      DIST_K_SORTED},
        {"Interleaved",   DIST_INTERLEAVED}
    };
    const size_t dataset_count = ARRAY_LEN(datasets);

    size_t sizes[MAX_CUSTOM_SIZES];
    size_t size_count = 0;
    if (!parse_sizes_csv(cfg->sizes_csv, sizes, &size_count)) {
        csv_close(csv_fp);
        csv_close(raw_csv_fp);
        return EXIT_FAILURE;
    }

    const uint64_t max_mem_bytes = (uint64_t)cfg->max_mem_mb * UINT64_C(1024) * UINT64_C(1024);

    double *samples = malloc(algo_count * (size_t)cfg->num_seeds * sizeof(double));
    BenchStats *stats = malloc(algo_count * sizeof(BenchStats));
    if (!samples || !stats) {
        fprintf(stderr, "Memory allocation failed for timing samples\n");
        free(samples);
        free(stats);
        csv_close(csv_fp);
        csv_close(raw_csv_fp);
        return EXIT_FAILURE;
    }

    const char *alloc_name = alloc_mode_name(cfg->alloc_mode);
    printf("Benchmarking %zu variant(s) | Elem: %s (%zu B) | Base: %s | Working set: %zu MB | Max mem: %zu MB | Alloc: %s | Seeds: %d | Metric: median \xc2\xb1 IQR (ms)\n",
           algo_count, ELEM_TYPE_NAME, sizeof(Elem), algos[base_idx].name,
           cfg->working_set_mb, cfg->max_mem_mb, alloc_name, cfg->num_seeds);
    if (cfg->csv_path) {
        printf("Exporting full stats to: %s\n", cfg->csv_path);
    }
    if (cfg->raw_csv_path) {
        printf("Exporting raw samples to: %s\n", cfg->raw_csv_path);
    }
    printf("\n");

    printf("%-15s | %9s | %7s | %-17s ",
           "Dataset", "Size", "Batch", algos[base_idx].name);
    for (size_t a = 0; a < algo_count; a++) {
        if (a == base_idx) {
            continue;
        }
        printf("| %-17s | %8s ", algos[a].name, "Speedup");
    }
    printf("\n");
    print_separator(algo_count);

    for (size_t s = 0; s < size_count; s++) {
        size_t n = sizes[s];
        size_t batch_count = calc_batch_count(n, working_set_bytes);
        uint64_t peak_bytes = estimate_peak_bytes(n, batch_count);
        if (peak_bytes > max_mem_bytes) {
            printf("[SKIP] n=%zu (batch=%zu) requires ~%.1f MB peak (> max-mem %zu MB for %s)\n",
                   n, batch_count, (double)peak_bytes / (1024.0 * 1024.0),
                   cfg->max_mem_mb, ELEM_TYPE_NAME);
            print_separator(algo_count);
            fflush(stdout);
            continue;
        }
        size_t batch_elems = batch_count * n;

        Elem *base_batch = alloc_aligned64(batch_elems * sizeof(Elem));
        Elem *work_batch = alloc_aligned64(batch_elems * sizeof(Elem));
        if (!base_batch || !work_batch) {
            fprintf(stderr, "Memory allocation failed for n=%zu (batch=%zu)\n", n, batch_count);
            free(base_batch);
            free(work_batch);
            free(samples);
            free(stats);
            csv_close(csv_fp);
            csv_close(raw_csv_fp);
            return EXIT_FAILURE;
        }

        for (size_t d = 0; d < dataset_count; d++) {
            Distribution dist = datasets[d].type;
            benchmark_run_case(algos, algo_count,
                               dataset_batch_adapter, &dist,
                               is_stochastic_dist(dist), (uint64_t)dist,
                               datasets[d].name, n, batch_count,
                               base_batch, work_batch,
                               cfg->alloc_mode,
                               cfg->num_seeds, samples, stats);

            const double *base_samples = samples + base_idx * (size_t)cfg->num_seeds;
            double base_med = stats[base_idx].median_ms;

            printf("%-15s | %9zu | %7zu | ",
                   datasets[d].name, n, batch_count);
            print_time_cell(base_med, stats[base_idx].iqr_ms);

            for (size_t a = 0; a < algo_count; a++) {
                const double *algo_samples = samples + a * (size_t)cfg->num_seeds;
                double speedup = (stats[a].median_ms > 0.0)
                                     ? (base_med / stats[a].median_ms)
                                     : 0.0;
                PairedSpeedup paired = stats_paired_speedup(base_samples,
                                                            algo_samples,
                                                            (size_t)cfg->num_seeds);

                if (csv_fp) {
                    csv_write_row(csv_fp, datasets[d].name, n, batch_count,
                                  cfg->working_set_mb, algos[a].name,
                                  algos[base_idx].name, &stats[a], speedup, &paired);
                }

                if (raw_csv_fp) {
                    for (int seed_idx = 0; seed_idx < cfg->num_seeds; seed_idx++) {
                        csv_write_raw_row(raw_csv_fp, datasets[d].name, n, batch_count,
                                          cfg->working_set_mb, alloc_name,
                                          algos[a].name, seed_idx, algo_samples[seed_idx]);
                    }
                }

                if (a == base_idx) {
                    continue;
                }
                printf("| ");
                print_time_cell(stats[a].median_ms, stats[a].iqr_ms);
                printf("| %7.2fx ", paired.median);
            }
            printf("\n");
            fflush(stdout);
        }

        print_separator(algo_count);
        free(base_batch);
        free(work_batch);
    }

    free(samples);
    free(stats);
    csv_close(csv_fp);
    csv_close(raw_csv_fp);
    return EXIT_SUCCESS;
}

#else
static void print_count_separator(void) {
    printf("----------------+-----------+-----------------------+-----------------------+-----------------------+-----------------------+-----------+-----------\n");
}

static int run_standard_suite(const Algorithm *algos, size_t algo_count,
                              size_t base_idx, const BenchConfig *cfg) {
    (void)base_idx;

    FILE *csv_fp = NULL;
    if (cfg->csv_path) {
        csv_fp = csv_open_counts(cfg->csv_path);
        if (!csv_fp) {
            return EXIT_FAILURE;
        }
    }

    FILE *raw_csv_fp = NULL;
    if (cfg->raw_csv_path) {
        raw_csv_fp = csv_open_counts_raw(cfg->raw_csv_path);
        if (!raw_csv_fp) {
            csv_close(csv_fp);
            return EXIT_FAILURE;
        }
    }

    const DatasetSpec datasets[] = {
        {"Random",        DIST_RANDOM},
        {"Sorted",        DIST_SORTED},
        {"Nearly Sorted", DIST_NEARLY_SORTED},
        {"Reversed",      DIST_REVERSED},
        {"Few Unique",    DIST_FEW_UNIQUE},
        {"All Equal",     DIST_ALL_EQUAL},
        {"Sorted + Tail", DIST_SORTED_TAIL},
        {"Sawtooth",      DIST_SAWTOOTH},
        {"Organ Pipe",    DIST_ORGAN_PIPE},
        {"Rotated",       DIST_ROTATED},
        {"k-Sorted",      DIST_K_SORTED},
        {"Interleaved",   DIST_INTERLEAVED}
    };
    const size_t dataset_count = ARRAY_LEN(datasets);

    size_t sizes[MAX_CUSTOM_SIZES];
    size_t size_count = 0;
    if (!parse_sizes_csv(cfg->sizes_csv, sizes, &size_count)) {
        csv_close(csv_fp);
        csv_close(raw_csv_fp);
        return EXIT_FAILURE;
    }

    const uint64_t max_mem_bytes = (uint64_t)cfg->max_mem_mb * UINT64_C(1024) * UINT64_C(1024);

    OpCounts *samples = malloc(algo_count * (size_t)cfg->num_seeds * sizeof(OpCounts));
    OpCounts *medians = malloc(algo_count * sizeof(OpCounts));
    if (!samples || !medians) {
        fprintf(stderr, "Memory allocation failed for operation count samples\n");
        free(samples);
        free(medians);
        csv_close(csv_fp);
        csv_close(raw_csv_fp);
        return EXIT_FAILURE;
    }

    printf("Counting operations for %zu variant(s) | Elem: %s (%zu B) | Max mem: %zu MB | Seeds: %d | Alloc: %s | Metric: median across seeds\n",
           algo_count, ELEM_TYPE_NAME, sizeof(Elem), cfg->max_mem_mb,
           cfg->num_seeds, alloc_mode_name(cfg->alloc_mode));
    if (cfg->csv_path) {
        printf("Exporting operation counts to: %s\n", cfg->csv_path);
    }
    if (cfg->raw_csv_path) {
        printf("Exporting raw operation counts to: %s\n", cfg->raw_csv_path);
    }
    printf("\n");

    printf("%-15s | %9s | %-21s | %21s | %21s | %21s | %9s | %9s\n",
           "Dataset", "Size", "Algorithm",
           "Comparisons ( /n )", "Moves ( /n )", "Merge Cost ( /n )",
           "Merges", "Runs");
    print_count_separator();

    for (size_t s = 0; s < size_count; s++) {
        size_t n = sizes[s];
        uint64_t peak_bytes = estimate_peak_bytes(n, 1);
        if (peak_bytes > max_mem_bytes) {
            printf("[SKIP] n=%zu requires ~%.1f MB peak (> max-mem %zu MB for %s)\n",
                   n, (double)peak_bytes / (1024.0 * 1024.0),
                   cfg->max_mem_mb, ELEM_TYPE_NAME);
            print_count_separator();
            fflush(stdout);
            continue;
        }
        double dn = (double)n;

        Elem *base_arr = alloc_aligned64(n * sizeof(Elem));
        Elem *work_arr = alloc_aligned64(n * sizeof(Elem));
        if (!base_arr || !work_arr) {
            fprintf(stderr, "Memory allocation failed for n=%zu\n", n);
            free(base_arr);
            free(work_arr);
            free(samples);
            free(medians);
            csv_close(csv_fp);
            csv_close(raw_csv_fp);
            return EXIT_FAILURE;
        }

        for (size_t d = 0; d < dataset_count; d++) {
            Distribution dist = datasets[d].type;
            benchmark_count_case(algos, algo_count,
                                 dataset_batch_adapter, &dist,
                                 is_stochastic_dist(dist), (uint64_t)dist,
                                 datasets[d].name, n,
                                 base_arr, work_arr,
                                 cfg->alloc_mode,
                                 cfg->num_seeds, samples, medians);

            for (size_t a = 0; a < algo_count; a++) {
                const OpCounts *m = &medians[a];
                printf("%-15s | %9zu | %-21s | %12" PRIu64 " (%6.2f) | %12" PRIu64 " (%6.2f) | %12" PRIu64 " (%6.2f) | %9" PRIu64 " | %9" PRIu64 "\n",
                       (a == 0) ? datasets[d].name : "",
                       n, algos[a].name,
                       m->comparisons, (double)m->comparisons / dn,
                       m->moves, (double)m->moves / dn,
                       m->merge_cost, (double)m->merge_cost / dn,
                       m->merges, m->runs);

                if (csv_fp) {
                    csv_write_count_row(csv_fp, datasets[d].name, n,
                                        (size_t)cfg->num_seeds, algos[a].name, m);
                }
                if (raw_csv_fp) {
                    const OpCounts *algo_samples = samples + a * (size_t)cfg->num_seeds;
                    for (int seed_idx = 0; seed_idx < cfg->num_seeds; seed_idx++) {
                        csv_write_count_raw_row(raw_csv_fp, datasets[d].name, n,
                                                algos[a].name, seed_idx,
                                                &algo_samples[seed_idx]);
                    }
                }
            }
            print_count_separator();
            fflush(stdout);
        }

        free(base_arr);
        free(work_arr);
    }

    free(samples);
    free(medians);
    csv_close(csv_fp);
    csv_close(raw_csv_fp);
    return EXIT_SUCCESS;
}

#endif

int main(int argc, char *argv[]) {
    const Algorithm all_algos[] = {
        {"top_down",              mergesort_top_down,              mergesort_top_down_buf},
        {"wild",                  mergesort_wild,                  mergesort_wild_buf},
        {"powersort",             mergesort_powersort,             mergesort_powersort_buf},
        {"powersort_minrun",      mergesort_powersort_minrun,      mergesort_powersort_minrun_buf},
        {"powersort_trie",        mergesort_powersort_trie,        mergesort_powersort_trie_buf},
        {"powersort_trie_minrun", mergesort_powersort_trie_minrun, mergesort_powersort_trie_minrun_buf},
        {"powersort_trie_128bit", mergesort_powersort_trie_128bit, mergesort_powersort_trie_128bit_buf}
        /* Add new variants here */
    };
    const size_t all_count = ARRAY_LEN(all_algos);

    BenchConfig cfg;
    if (!parse_args(argc, argv, all_algos, all_count, &cfg)) {
        print_usage(argv[0], all_algos, all_count);
        return EXIT_FAILURE;
    }

    Algorithm selected[ARRAY_LEN(all_algos)];
    size_t selected_count = 0;
    if (!select_algorithms(all_algos, all_count, cfg.algos_csv,
                           selected, &selected_count)) {
        print_usage(argv[0], all_algos, all_count);
        return EXIT_FAILURE;
    }

    size_t base_idx = 0;
    if (cfg.base_name) {
        int found = find_algorithm(selected, selected_count, cfg.base_name);
        if (found < 0) {
            if (find_algorithm(all_algos, all_count, cfg.base_name) >= 0) {
                fprintf(stderr, "Base algorithm '%s' must be included in --algos\n",
                        cfg.base_name);
            } else {
                fprintf(stderr, "Unknown base algorithm: '%s'\n", cfg.base_name);
            }
            print_usage(argv[0], all_algos, all_count);
            return EXIT_FAILURE;
        }
        base_idx = (size_t)found;
    }

    if (cfg.sweep_name) {
        return sweeps_run(selected, selected_count, base_idx, cfg.sweep_name,
                          cfg.sweep_n, cfg.num_seeds, cfg.working_set_mb,
                          cfg.alloc_mode, cfg.csv_path, cfg.raw_csv_path);
    }

    return run_standard_suite(selected, selected_count, base_idx, &cfg);
}