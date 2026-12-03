#define _POSIX_C_SOURCE 200809L

#include "mergesort.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    const char *name;
    sort_fn fn;
} Algorithm;

typedef enum {
    DIST_RANDOM,
    DIST_SORTED,
    DIST_NEARLY_SORTED,
    DIST_REVERSED,
    DIST_FEW_UNIQUE,
    DIST_ALL_EQUAL,
    DIST_SORTED_TAIL,
    DIST_SAWTOOTH,
    DIST_ORGAN_PIPE,
    DIST_ROTATED,
    DIST_K_SORTED,
    DIST_INTERLEAVED
} Distribution;

typedef struct {
    const char *name;
    Distribution type;
} DatasetSpec;

static double now_ms(void) {
#if defined(CLOCK_MONOTONIC)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
#else
    return ((double)clock() / (double)CLOCKS_PER_SEC) * 1000.0;
#endif
}

/* Recursively separates even/odd elements to maximize merge comparisons. */
static void make_interleaved(int *arr, int *tmp, size_t n) {
    if (n <= 1) {
        return;
    }

    size_t left_len = n / 2;
    size_t right_len = n - left_len;

    memcpy(tmp, arr, n * sizeof(int));

    for (size_t i = 0; i < left_len; i++) {
        arr[i] = tmp[2 * i + 1];
    }
    for (size_t i = 0; i < right_len; i++) {
        arr[left_len + i] = tmp[2 * i];
    }

    make_interleaved(arr, tmp, left_len);
    make_interleaved(arr + left_len, tmp, right_len);
}

static void fill_array(int *arr, size_t n, Distribution dist) {
    switch (dist) {
        case DIST_RANDOM:
            for (size_t i = 0; i < n; i++) {
                arr[i] = rand();
            }
            break;

        case DIST_SORTED:
            for (size_t i = 0; i < n; i++) {
                arr[i] = (int)i;
            }
            break;

        case DIST_NEARLY_SORTED:
            for (size_t i = 0; i < n; i++) {
                arr[i] = (int)i;
            }
            /* Swap ~2% of elements */
            for (size_t i = 0; i < n / 50; i++) {
                size_t a = (size_t)rand() % n;
                size_t b = (size_t)rand() % n;
                int tmp = arr[a];
                arr[a] = arr[b];
                arr[b] = tmp;
            }
            break;

        case DIST_REVERSED:
            for (size_t i = 0; i < n; i++) {
                arr[i] = (int)(n - i);
            }
            break;

        case DIST_FEW_UNIQUE:
            for (size_t i = 0; i < n; i++) {
                arr[i] = rand() % 10;
            }
            break;

        case DIST_ALL_EQUAL:
            for (size_t i = 0; i < n; i++) {
                arr[i] = 7;
            }
            break;

        case DIST_SORTED_TAIL: {
            size_t split = (n * 95) / 100;
            for (size_t i = 0; i < split; i++) {
                arr[i] = (int)i;
            }
            for (size_t i = split; i < n; i++) {
                arr[i] = rand() % (int)(n > 0 ? n : 1);
            }
            break;
        }

        case DIST_SAWTOOTH: {
            size_t run = n / 20;
            if (run == 0) {
                run = 1;
            }
            for (size_t i = 0; i < n; i++) {
                arr[i] = (int)(i % run);
            }
            break;
        }

        case DIST_ORGAN_PIPE: {
            size_t half = n / 2;
            for (size_t i = 0; i < half; i++) {
                arr[i] = (int)i;
            }
            for (size_t i = half; i < n; i++) {
                arr[i] = (int)(n - 1 - i);
            }
            break;
        }

        case DIST_ROTATED: {
            size_t offset = n / 3;
            for (size_t i = 0; i < n; i++) {
                arr[i] = (int)((i + offset) % n);
            }
            break;
        }

        case DIST_K_SORTED: {
            const size_t k = 32;
            for (size_t i = 0; i < n; i++) {
                arr[i] = (int)i;
            }
            /* Fisher-Yates shuffle inside each block of size k */
            for (size_t start = 0; start < n; start += k) {
                size_t end = (start + k < n) ? (start + k) : n;
                for (size_t i = end - 1; i > start; i--) {
                    size_t j = start + ((size_t)rand() % (i - start + 1));
                    int tmp = arr[i];
                    arr[i] = arr[j];
                    arr[j] = tmp;
                }
            }
            break;
        }

        case DIST_INTERLEAVED: {
            for (size_t i = 0; i < n; i++) {
                arr[i] = (int)i;
            }
            int *tmp = malloc(n * sizeof(int));
            if (tmp) {
                make_interleaved(arr, tmp, n);
                free(tmp);
            }
            break;
        }
    }
}

static double benchmark_algo(const Algorithm *algo, const int *base, int *work, size_t n, int runs) {
    /* Warm-up run */
    memcpy(work, base, n * sizeof(int));
    algo->fn(work, n);

    double total_ms = 0.0;
    for (int r = 0; r < runs; r++) {
        memcpy(work, base, n * sizeof(int));

        double start = now_ms();
        algo->fn(work, n);
        double end = now_ms();

        if (!is_sorted(work, n)) {
            fprintf(stderr, "ERROR: '%s' failed to sort array of size %zu\n", algo->name, n);
            exit(EXIT_FAILURE);
        }

        total_ms += (end - start);
    }

    return total_ms / (double)runs;
}

static int find_algorithm(const Algorithm *algos, size_t count, const char *name) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(algos[i].name, name) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static void print_separator(size_t algo_count) {
    printf("----------------+-----------+--------------");
    for (size_t a = 1; a < algo_count; a++) {
        printf("+--------------+----------");
    }
    printf("\n");
}

int main(int argc, char *argv[]) {
    const Algorithm algos[] = {
        {"top_down", mergesort_top_down},
        {"wild",    mergesort_wild},
        {"powersort", mergesort_powersort},
        {"powersort_trie", mergesort_powersort_trie}
        /* Add new variants here */
    };
    const size_t algo_count = sizeof(algos) / sizeof(algos[0]);

    size_t base_idx = 0;
    if (argc > 1) {
        int found = find_algorithm(algos, algo_count, argv[1]);
        if (found < 0) {
            fprintf(stderr, "Unknown base algorithm: '%s'\nAvailable:", argv[1]);
            for (size_t a = 0; a < algo_count; a++) {
                fprintf(stderr, " %s", algos[a].name);
            }
            fprintf(stderr, "\n");
            return EXIT_FAILURE;
        }
        base_idx = (size_t)found;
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
    const size_t dataset_count = sizeof(datasets) / sizeof(datasets[0]);

    const size_t sizes[] = {10000, 100000, 500000, 1000000, 2000000};
    const size_t size_count = sizeof(sizes) / sizeof(sizes[0]);
    const int runs = 10;

    srand(42);

    printf("Benchmarking %zu variant(s) | Base: %s (%d timed runs + 1 warm-up per case)\n\n",
           algo_count, algos[base_idx].name, runs);

    printf("%-15s | %9s | %12s ", "Dataset", "Size", algos[base_idx].name);
    for (size_t a = 0; a < algo_count; a++) {
        if (a == base_idx) {
            continue;
        }
        printf("| %12s | %8s ", algos[a].name, "Speedup");
    }
    printf("\n");
    print_separator(algo_count);

    for (size_t s = 0; s < size_count; s++) {
        size_t n = sizes[s];
        int *base = malloc(n * sizeof(int));
        int *work = malloc(n * sizeof(int));
        if (!base || !work) {
            fprintf(stderr, "Memory allocation failed for n=%zu\n", n);
            free(base);
            free(work);
            return EXIT_FAILURE;
        }

        for (size_t d = 0; d < dataset_count; d++) {
            fill_array(base, n, datasets[d].type);

            double base_ms = benchmark_algo(&algos[base_idx], base, work, n, runs);
            printf("%-15s | %9zu | %9.3f ms ", datasets[d].name, n, base_ms);

            for (size_t a = 0; a < algo_count; a++) {
                if (a == base_idx) {
                    continue;
                }
                double avg_ms = benchmark_algo(&algos[a], base, work, n, runs);
                double speedup = (avg_ms > 0.0) ? (base_ms / avg_ms) : 0.0;
                printf("| %9.3f ms | %7.2fx ", avg_ms, speedup);
            }
            printf("\n");
        }

        print_separator(algo_count);
        free(base);
        free(work);
    }

    return 0;
}