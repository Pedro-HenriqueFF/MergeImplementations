#define _POSIX_C_SOURCE 200809L

#include "datasets.h"
#include "mergesort.h"
#include "stats.h"
#include "utils.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ARRAY_LEN(arr)         (sizeof(arr) / sizeof((arr)[0]))
#define DEFAULT_NUM_SEEDS      5
#define DEFAULT_WORKING_SET_MB 128
#define BASE_SEED              UINT64_C(2000)

typedef struct {
    const char *name;
    sort_fn fn;
} Algorithm;

typedef struct {
    size_t base_idx;
    int num_seeds;
    size_t working_set_mb;
    const char *csv_path;
} BenchConfig;

static double now_ms(void) {
#if defined(CLOCK_MONOTONIC)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
#else
    return ((double)clock() / (double)CLOCKS_PER_SEC) * 1000.0;
#endif
}

static size_t calc_batch_count(size_t n, size_t working_set_bytes) {
    size_t arr_bytes = n * sizeof(int);
    if (arr_bytes == 0 || working_set_bytes <= arr_bytes) {
        return 1;
    }
    return (working_set_bytes + arr_bytes - 1) / arr_bytes;
}

static void benchmark_case(const Algorithm *algos, size_t algo_count,
                           Distribution dist, const char *dist_name,
                           size_t n, size_t batch_count,
                           int *base_batch, int *work_batch,
                           int num_seeds, double *samples,
                           BenchStats *stats_out) {
    const size_t batch_bytes = batch_count * n * sizeof(int);
    const bool stochastic = is_stochastic_dist(dist);

    if (!stochastic) {
        RngState det_rng;
        rng_seed(&det_rng, BASE_SEED);
        fill_batch(base_batch, n, batch_count, dist, &det_rng);
    }

    /* Single-array warm-up per algorithm */
    {
        if (stochastic) {
            RngState warmup_rng;
            rng_seed(&warmup_rng, BASE_SEED - 1);
            fill_array(base_batch, n, dist, &warmup_rng);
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
                            ^ ((uint64_t)dist << 16)
                            ^ ((uint64_t)n << 32);
            RngState rng;
            rng_seed(&rng, seed);
            fill_batch(base_batch, n, batch_count, dist, &rng);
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
                            algos[a].name, dist_name, n, seed_idx, b);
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
            "       %s [--base <algo>] [--seeds <N>] [--ws <MB>] [--csv <path>]\n"
            "Available algorithms:",
            prog, prog);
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
    cfg->csv_path = NULL;

    int pos_idx = 0;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            print_usage(argv[0], algos, algo_count);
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
        } else if (strcmp(arg, "-o") == 0 || strcmp(arg, "--csv") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing path for %s\n", arg);
                return false;
            }
            cfg->csv_path = argv[++i];
        } else if (arg[0] == '-') {
            fprintf(stderr, "Unknown option: '%s'\n", arg);
            return false;
        } else {
            /* Backward-compatible positional args: [base_algo] [num_seeds] [working_set_mb] */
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

int main(int argc, char *argv[]) {
    const Algorithm algos[] = {
        {"top_down",       mergesort_top_down},
        {"wild",           mergesort_wild},
        {"powersort",      mergesort_powersort},
        {"powersort_trie", mergesort_powersort_trie}
        /* Add new variants here */
    };
    const size_t algo_count = ARRAY_LEN(algos);

    BenchConfig cfg;
    if (!parse_args(argc, argv, algos, algo_count, &cfg)) {
        print_usage(argv[0], algos, algo_count);
        return EXIT_FAILURE;
    }

    FILE *csv_fp = NULL;
    if (cfg.csv_path) {
        csv_fp = csv_open(cfg.csv_path);
        if (!csv_fp) {
            return EXIT_FAILURE;
        }
    }

    const size_t working_set_bytes = cfg.working_set_mb * (size_t)1024 * (size_t)1024;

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

    double *samples = malloc(algo_count * (size_t)cfg.num_seeds * sizeof(double));
    if (!samples) {
        fprintf(stderr, "Memory allocation failed for timing samples\n");
        csv_close(csv_fp);
        return EXIT_FAILURE;
    }

    printf("Benchmarking %zu variant(s) | Base: %s | Working set: %zu MB | Seeds: %d | Metric: median \xc2\xb1 IQR (ms)\n",
           algo_count, algos[cfg.base_idx].name, cfg.working_set_mb, cfg.num_seeds);
    if (cfg.csv_path) {
        printf("Exporting full stats to: %s\n", cfg.csv_path);
    }
    printf("\n");

    printf("%-15s | %9s | %6s | %-17s ",
           "Dataset", "Size", "Batch", algos[cfg.base_idx].name);
    for (size_t a = 0; a < algo_count; a++) {
        if (a == cfg.base_idx) {
            continue;
        }
        printf("| %-17s | %8s ", algos[a].name, "Speedup");
    }
    printf("\n");
    print_separator(algo_count);

    BenchStats stats[ARRAY_LEN(algos)];

    for (size_t s = 0; s < size_count; s++) {
        size_t n = sizes[s];
        size_t batch_count = calc_batch_count(n, working_set_bytes);
        size_t batch_elems = batch_count * n;

        int *base_batch = malloc(batch_elems * sizeof(int));
        int *work_batch = malloc(batch_elems * sizeof(int));
        if (!base_batch || !work_batch) {
            fprintf(stderr, "Memory allocation failed for n=%zu (batch=%zu)\n", n, batch_count);
            free(base_batch);
            free(work_batch);
            free(samples);
            csv_close(csv_fp);
            return EXIT_FAILURE;
        }

        for (size_t d = 0; d < dataset_count; d++) {
            benchmark_case(algos, algo_count,
                           datasets[d].type, datasets[d].name,
                           n, batch_count,
                           base_batch, work_batch,
                           cfg.num_seeds, samples, stats);

            double base_med = stats[cfg.base_idx].median_ms;

            printf("%-15s | %9zu | %6zu | %8.3f \xc2\xb1 %6.3f ",
                   datasets[d].name, n, batch_count,
                   base_med, stats[cfg.base_idx].iqr_ms);

            for (size_t a = 0; a < algo_count; a++) {
                double speedup = (stats[a].median_ms > 0.0)
                                     ? (base_med / stats[a].median_ms)
                                     : 0.0;

                if (csv_fp) {
                    csv_write_row(csv_fp, datasets[d].name, n, batch_count,
                                  cfg.working_set_mb, algos[a].name,
                                  algos[cfg.base_idx].name, &stats[a], speedup);
                }

                if (a == cfg.base_idx) {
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
    csv_close(csv_fp);
    return 0;
}