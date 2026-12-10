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

#define ARRAY_LEN(arr)         (sizeof(arr) / sizeof((arr)[0]))
#define DEFAULT_NUM_SEEDS      5
#define DEFAULT_WORKING_SET_MB 128
#define DEFAULT_SWEEP_N        1000000

typedef struct {
    size_t base_idx;
    int num_seeds;
    size_t working_set_mb;
    AllocMode alloc_mode;
    const char *csv_path;
    const char *sweep_name;
    size_t sweep_n;
} BenchConfig;

static void dataset_batch_adapter(int *batch, size_t n, size_t batch_count,
                                  RngState *rng, const void *ctx) {
    Distribution dist = *(const Distribution *)ctx;
    fill_batch(batch, n, batch_count, dist, rng);
}

static int find_algorithm(const Algorithm *algos, size_t count, const char *name) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(algos[i].name, name) == 0) {
            return (int)i;
        }
    }
    return -1;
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
            "       %s [--base <algo>] [--seeds <N>] [--ws <MB>] [--alloc-mode <prealloc|internal>] [--csv <path>]\n"
            "       %s --sweep <name|all> [--n <size>] [--base <algo>] [--seeds <N>] [--ws <MB>] [--alloc-mode <prealloc|internal>] [--csv <path>]\n"
            "       %s --list-sweeps\n"
            "Available algorithms:",
            prog, prog, prog, prog);
    for (size_t a = 0; a < algo_count; a++) {
        fprintf(stderr, " %s", algos[a].name);
    }
    fprintf(stderr, "\n");
}

static bool parse_args(int argc, char *argv[],
                       const Algorithm *algos, size_t algo_count,
                       BenchConfig *cfg) {
    cfg->base_idx = 0;
    cfg->num_seeds = DEFAULT_NUM_SEEDS;
    cfg->working_set_mb = DEFAULT_WORKING_SET_MB;
    cfg->alloc_mode = ALLOC_MODE_PREALLOC;
    cfg->csv_path = NULL;
    cfg->sweep_name = NULL;
    cfg->sweep_n = DEFAULT_SWEEP_N;

    int pos_idx = 0;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            print_usage(argv[0], algos, algo_count);
            exit(EXIT_SUCCESS);
        } else if (strcmp(arg, "--list-sweeps") == 0) {
            sweeps_print_list(stdout);
            exit(EXIT_SUCCESS);
        } else if (strcmp(arg, "-b") == 0 || strcmp(arg, "--base") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for %s\n", arg);
                return false;
            }
            int found = find_algorithm(algos, algo_count, argv[++i]);
            if (found < 0) {
                fprintf(stderr, "Unknown base algorithm: '%s'\n", argv[i]);
                return false;
            }
            cfg->base_idx = (size_t)found;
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
                fprintf(stderr, "Invalid --alloc-mode: '%s' (expected 'prealloc' or 'internal')\n", mode);
                return false;
            }
        } else if (strcmp(arg, "-o") == 0 || strcmp(arg, "--csv") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing path for %s\n", arg);
                return false;
            }
            cfg->csv_path = argv[++i];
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
        } else if (arg[0] == '-') {
            fprintf(stderr, "Unknown option: '%s'\n", arg);
            return false;
        } else {
            if (pos_idx == 0) {
                int found = find_algorithm(algos, algo_count, arg);
                if (found < 0) {
                    fprintf(stderr, "Unknown base algorithm: '%s'\n", arg);
                    return false;
                }
                cfg->base_idx = (size_t)found;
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

static void print_separator(size_t algo_count) {
    printf("----------------+-----------+--------+-------------------");
    for (size_t a = 1; a < algo_count; a++) {
        printf("+-------------------+----------");
    }
    printf("\n");
}

static int run_standard_suite(const Algorithm *algos, size_t algo_count,
                              const BenchConfig *cfg) {
    FILE *csv_fp = NULL;
    if (cfg->csv_path) {
        csv_fp = csv_open(cfg->csv_path);
        if (!csv_fp) {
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

    const size_t sizes[] = {10000, 100000, 500000, 1000000, 2000000};
    const size_t size_count = ARRAY_LEN(sizes);

    double *samples = malloc(algo_count * (size_t)cfg->num_seeds * sizeof(double));
    BenchStats *stats = malloc(algo_count * sizeof(BenchStats));
    if (!samples || !stats) {
        fprintf(stderr, "Memory allocation failed for timing samples\n");
        free(samples);
        free(stats);
        csv_close(csv_fp);
        return EXIT_FAILURE;
    }

    printf("Benchmarking %zu variant(s) | Base: %s | Working set: %zu MB | Alloc: %s | Seeds: %d | Metric: median \xc2\xb1 IQR (ms)\n",
           algo_count, algos[cfg->base_idx].name, cfg->working_set_mb,
           alloc_mode_name(cfg->alloc_mode), cfg->num_seeds);
    if (cfg->csv_path) {
        printf("Exporting full stats to: %s\n", cfg->csv_path);
    }
    printf("\n");

    printf("%-15s | %9s | %6s | %-17s ",
           "Dataset", "Size", "Batch", algos[cfg->base_idx].name);
    for (size_t a = 0; a < algo_count; a++) {
        if (a == cfg->base_idx) {
            continue;
        }
        printf("| %-17s | %8s ", algos[a].name, "Speedup");
    }
    printf("\n");
    print_separator(algo_count);

    for (size_t s = 0; s < size_count; s++) {
        size_t n = sizes[s];
        size_t batch_count = calc_batch_count(n, working_set_bytes);
        size_t batch_elems = batch_count * n;

        int *base_batch = alloc_aligned64(batch_elems * sizeof(int));
        int *work_batch = alloc_aligned64(batch_elems * sizeof(int));
        if (!base_batch || !work_batch) {
            fprintf(stderr, "Memory allocation failed for n=%zu (batch=%zu)\n", n, batch_count);
            free(base_batch);
            free(work_batch);
            free(samples);
            free(stats);
            csv_close(csv_fp);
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

            double base_med = stats[cfg->base_idx].median_ms;

            printf("%-15s | %9zu | %6zu | %8.3f \xc2\xb1 %6.3f ",
                   datasets[d].name, n, batch_count,
                   base_med, stats[cfg->base_idx].iqr_ms);

            for (size_t a = 0; a < algo_count; a++) {
                double speedup = (stats[a].median_ms > 0.0)
                                     ? (base_med / stats[a].median_ms)
                                     : 0.0;

                if (csv_fp) {
                    csv_write_row(csv_fp, datasets[d].name, n, batch_count,
                                  cfg->working_set_mb, algos[a].name,
                                  algos[cfg->base_idx].name, &stats[a], speedup);
                }

                if (a == cfg->base_idx) {
                    continue;
                }
                printf("| %8.3f \xc2\xb1 %6.3f | %7.2fx ",
                       stats[a].median_ms, stats[a].iqr_ms, speedup);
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
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[]) {
    const Algorithm algos[] = {
        {"top_down",              mergesort_top_down,              mergesort_top_down_buf},
        {"wild",                  mergesort_wild,                  mergesort_wild_buf},
        {"powersort",             mergesort_powersort,             mergesort_powersort_buf},
        {"powersort_minrun",      mergesort_powersort_minrun,      mergesort_powersort_minrun_buf},
        {"powersort_trie",        mergesort_powersort_trie,        mergesort_powersort_trie_buf},
        {"powersort_trie_minrun", mergesort_powersort_trie_minrun, mergesort_powersort_trie_minrun_buf}
        //{"powersort_trie_128bit", mergesort_powersort_trie_128bit, mergesort_powersort_trie_128bit_buf}
        /* Add new variants here */
    };
    const size_t algo_count = ARRAY_LEN(algos);

    BenchConfig cfg;
    if (!parse_args(argc, argv, algos, algo_count, &cfg)) {
        print_usage(argv[0], algos, algo_count);
        return EXIT_FAILURE;
    }

    if (cfg.sweep_name) {
        return sweeps_run(algos, algo_count, cfg.base_idx, cfg.sweep_name,
                          cfg.sweep_n, cfg.num_seeds, cfg.working_set_mb,
                          cfg.alloc_mode, cfg.csv_path);
    }

    return run_standard_suite(algos, algo_count, &cfg);
}