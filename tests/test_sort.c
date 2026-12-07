#include "mergesort.h"
#include "utils.h"

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARRAY_LEN(arr) (sizeof(arr) / sizeof((arr)[0]))

static const int CANARY_LO = 0x5A5A5A5A;
static const int CANARY_HI = -0x5A5A5A5B;

typedef void (*SortFn)(int *arr, size_t n);

typedef struct {
    const char *name;
    SortFn fn;
} TestAlgo;

static const TestAlgo ALGOS[] = {
    {"top_down",              mergesort_top_down},
    {"wild",                  mergesort_wild},
    {"powersort",             mergesort_powersort},
    {"powersort_minrun",      mergesort_powersort_minrun},
    {"powersort_trie",        mergesort_powersort_trie},
    {"powersort_trie_minrun", mergesort_powersort_trie_minrun},
    {"powersort_trie_128bit", mergesort_powersort_trie_128bit}
};

static size_t g_checks_run = 0;
static size_t g_checks_failed = 0;

/* Self-contained deterministic PRNG so test_sort links only with CORE_OBJS. */
static uint64_t splitmix64_next(uint64_t *state) {
    uint64_t z = (*state += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

static int rand_int_full(uint64_t *rng) {
    uint32_t bits = (uint32_t)(splitmix64_next(rng) >> 32);
    int val;
    memcpy(&val, &bits, sizeof(val));
    return val;
}

static size_t rand_bounded(uint64_t *rng, size_t bound) {
    return (bound == 0) ? 0 : (size_t)(splitmix64_next(rng) % (uint64_t)bound);
}

/* Overflow-safe comparator for qsort reference (safe for INT_MIN / INT_MAX). */
static int cmp_int_ref(const void *a, const void *b) {
    int va = *(const int *)a;
    int vb = *(const int *)b;
    return (va > vb) - (va < vb);
}

/* Verifies all algorithms against one input case using canaries + qsort reference. */
static void verify_all_algos(const char *case_name, const int *input, size_t n) {
    int *expected = NULL;
    if (n > 0) {
        expected = malloc(n * sizeof(int));
        if (!expected) {
            fprintf(stderr, "OOM allocating expected buffer (n=%zu)\n", n);
            exit(EXIT_FAILURE);
        }
        memcpy(expected, input, n * sizeof(int));
        if (n > 1) {
            qsort(expected, n, sizeof(int), cmp_int_ref);
        }
    }

    int *guarded = malloc((n + 2) * sizeof(int));
    if (!guarded) {
        fprintf(stderr, "OOM allocating guarded buffer (n=%zu)\n", n);
        free(expected);
        exit(EXIT_FAILURE);
    }

    for (size_t a = 0; a < ARRAY_LEN(ALGOS); a++) {
        guarded[0] = CANARY_LO;
        guarded[n + 1] = CANARY_HI;
        if (n > 0) {
            memcpy(guarded + 1, input, n * sizeof(int));
        }

        int *arr = guarded + 1;
        ALGOS[a].fn(arr, n);
        g_checks_run++;

        bool ok = true;
        if (guarded[0] != CANARY_LO) {
            fprintf(stderr, "FAIL [%s] %s (n=%zu): underflow write before arr[0]\n",
                    ALGOS[a].name, case_name, n);
            ok = false;
        }
        if (guarded[n + 1] != CANARY_HI) {
            fprintf(stderr, "FAIL [%s] %s (n=%zu): overflow write past arr[n-1]\n",
                    ALGOS[a].name, case_name, n);
            ok = false;
        }
        if (ok && !is_sorted(arr, n)) {
            fprintf(stderr, "FAIL [%s] %s (n=%zu): output is not sorted\n",
                    ALGOS[a].name, case_name, n);
            ok = false;
        }
        if (ok && n > 0 && memcmp(arr, expected, n * sizeof(int)) != 0) {
            size_t bad = 0;
            while (bad < n && arr[bad] == expected[bad]) {
                bad++;
            }
            fprintf(stderr,
                    "FAIL [%s] %s (n=%zu): multiset mismatch at idx %zu (got %d, expected %d)\n",
                    ALGOS[a].name, case_name, n, bad, arr[bad], expected[bad]);
            ok = false;
        }

        if (!ok) {
            g_checks_failed++;
        }
    }

    free(guarded);
    free(expected);
}

/* 1. NULL and trivial sizes */
static void test_null_and_trivial(void) {
    for (size_t a = 0; a < ARRAY_LEN(ALGOS); a++) {
        ALGOS[a].fn(NULL, 0);
        ALGOS[a].fn(NULL, 10);
        g_checks_run += 2;
    }

    int dummy = 42;
    verify_all_algos("empty", &dummy, 0);
    verify_all_algos("single", &dummy, 1);

    int two_sorted[]   = {1, 2};
    int two_reversed[] = {2, 1};
    int two_equal[]    = {7, 7};
    int two_extremes[] = {INT_MAX, INT_MIN};
    verify_all_algos("two_sorted", two_sorted, 2);
    verify_all_algos("two_reversed", two_reversed, 2);
    verify_all_algos("two_equal", two_equal, 2);
    verify_all_algos("two_extremes", two_extremes, 2);
}

/* 2. Exhaustive permutations for n = 1..5 */
static void permute_and_test(int *arr, size_t n, size_t pos) {
    if (pos == n) {
        verify_all_algos("exhaustive_perm", arr, n);
        return;
    }
    for (size_t i = pos; i < n; i++) {
        int tmp = arr[pos];
        arr[pos] = arr[i];
        arr[i] = tmp;

        permute_and_test(arr, n, pos + 1);

        tmp = arr[pos];
        arr[pos] = arr[i];
        arr[i] = tmp;
    }
}

static void test_exhaustive_small(void) {
    /* All permutations of lengths 1..5 (153 cases) */
    for (size_t n = 1; n <= 5; n++) {
        int arr[5];
        for (size_t i = 0; i < n; i++) {
            arr[i] = (int)i;
        }
        permute_and_test(arr, n, 0);
    }

    /* All 2^6 = 64 binary sequences of length 6 */
    for (unsigned mask = 0; mask < (1U << 6); mask++) {
        int arr[6];
        for (size_t i = 0; i < 6; i++) {
            arr[i] = (int)((mask >> i) & 1U);
        }
        verify_all_algos("all_binary_6", arr, 6);
    }

    /* All 3^4 = 81 ternary sequences of length 4 (stresses equal + reversal runs) */
    for (unsigned code = 0; code < 81U; code++) {
        int arr[4];
        unsigned x = code;
        for (size_t i = 0; i < 4; i++) {
            arr[i] = (int)(x % 3U) - 1;
            x /= 3U;
        }
        verify_all_algos("all_ternary_4", arr, 4);
    }
}

/* 3. Structured patterns across MIN_RUN and power-of-two boundaries */
static void test_structured_patterns(void) {
    const size_t sizes[] = {
        3, 7, 15, 16, 17,
        23, 24, 25,       /* around MIN_RUN = 24 */
        47, 48, 49,       /* around 2 * MIN_RUN */
        63, 64, 65,
        127, 128, 129,
        1009, 4096
    };

    for (size_t s = 0; s < ARRAY_LEN(sizes); s++) {
        size_t n = sizes[s];
        int *arr = malloc(n * sizeof(int));
        if (!arr) {
            fprintf(stderr, "OOM in test_structured_patterns\n");
            exit(EXIT_FAILURE);
        }

        /* Sorted */
        for (size_t i = 0; i < n; i++) arr[i] = (int)i;
        verify_all_algos("sorted", arr, n);

        /* Strictly reversed */
        for (size_t i = 0; i < n; i++) arr[i] = (int)(n - i);
        verify_all_algos("reversed", arr, n);

        /* All equal */
        for (size_t i = 0; i < n; i++) arr[i] = -12345;
        verify_all_algos("all_equal", arr, n);

        /* Alternating extremes */
        for (size_t i = 0; i < n; i++) arr[i] = (i % 2 == 0) ? INT_MAX : INT_MIN;
        verify_all_algos("alt_extremes", arr, n);

        /* Plateau-drop pattern (tests strictly decreasing vs non-decreasing runs) */
        for (size_t i = 0; i < n; i++) {
            size_t m = i % 6;
            arr[i] = (m < 2) ? 5 : (m < 4) ? 5 - (int)(m - 1) : 1;
        }
        verify_all_algos("plateau_drop", arr, n);

        /* Ascending sawtooth */
        size_t period = (n >= 10) ? (n / 7) : 2;
        for (size_t i = 0; i < n; i++) arr[i] = (int)(i % period);
        verify_all_algos("sawtooth_asc", arr, n);

        /* Descending sawtooth */
        for (size_t i = 0; i < n; i++) arr[i] = (int)(period - (i % period));
        verify_all_algos("sawtooth_desc", arr, n);

        /* Organ pipe */
        size_t half = n / 2;
        for (size_t i = 0; i < half; i++) arr[i] = (int)i;
        for (size_t i = half; i < n; i++) arr[i] = (int)(n - 1 - i);
        verify_all_algos("organ_pipe", arr, n);

        /* Rotated */
        size_t rot = n / 3;
        for (size_t i = 0; i < n; i++) arr[i] = (int)((i + rot) % n);
        verify_all_algos("rotated", arr, n);

        free(arr);
    }
}

/* 4. Adversarial alternating short/long runs to exercise deep Powersort stacks */
static void test_skewed_run_stacks(void) {
    const size_t n = 10000;
    int *arr = malloc(n * sizeof(int));
    if (!arr) {
        fprintf(stderr, "OOM in test_skewed_run_stacks\n");
        exit(EXIT_FAILURE);
    }

    size_t pos = 0;
    size_t fib_a = 1;
    size_t fib_b = 2;
    size_t run_id = 0;

    while (pos < n) {
        size_t len = (run_id % 2 == 0) ? 1 : fib_a;
        if (pos + len > n) {
            len = n - pos;
        }

        if (run_id % 3 == 0) {
            /* Strictly descending run */
            for (size_t i = 0; i < len; i++) {
                arr[pos + i] = (int)(n - i * 2);
            }
        } else {
            /* Non-decreasing run */
            for (size_t i = 0; i < len; i++) {
                arr[pos + i] = (int)(i * 2);
            }
        }

        pos += len;
        if (run_id % 2 == 1) {
            size_t next = fib_a + fib_b;
            fib_a = fib_b;
            fib_b = (next < 2048) ? next : 2;
        }
        run_id++;
    }

    verify_all_algos("skewed_fib_runs", arr, n);
    free(arr);
}

/* 5. Randomized fuzzing across varied sizes and duplicate densities */
static void test_random_fuzz(void) {
    uint64_t rng = UINT64_C(0x123456789ABCDEF0);

    /* 60 random small/medium sizes (0..512) */
    for (int trial = 0; trial < 60; trial++) {
        size_t n = rand_bounded(&rng, 513);
        int *arr = (n > 0) ? malloc(n * sizeof(int)) : NULL;
        if (n > 0 && !arr) {
            fprintf(stderr, "OOM in test_random_fuzz\n");
            exit(EXIT_FAILURE);
        }

        int mode = trial % 4;
        for (size_t i = 0; i < n; i++) {
            if (mode == 0) {
                arr[i] = rand_int_full(&rng);
            } else if (mode == 1) {
                arr[i] = (int)rand_bounded(&rng, 3) - 1;
            } else if (mode == 2) {
                arr[i] = (int)rand_bounded(&rng, 16);
            } else {
                const int extremes[] = {INT_MIN, INT_MIN + 1, -1, 0, 1, INT_MAX - 1, INT_MAX};
                arr[i] = extremes[rand_bounded(&rng, ARRAY_LEN(extremes))];
            }
        }

        verify_all_algos("random_small_fuzz", arr, n);
        free(arr);
    }

    /* Larger random arrays (prime, power-of-2, odd) */
    const size_t large_sizes[] = {10000, 32768, 50003};
    for (size_t s = 0; s < ARRAY_LEN(large_sizes); s++) {
        size_t n = large_sizes[s];
        int *arr = malloc(n * sizeof(int));
        if (!arr) {
            fprintf(stderr, "OOM in large fuzz\n");
            exit(EXIT_FAILURE);
        }

        for (size_t i = 0; i < n; i++) {
            arr[i] = rand_int_full(&rng);
        }
        verify_all_algos("random_large_full", arr, n);

        for (size_t i = 0; i < n; i++) {
            arr[i] = (int)rand_bounded(&rng, 10);
        }
        verify_all_algos("random_large_dups", arr, n);

        free(arr);
    }
}

int main(void) {
    printf("Running unit tests for %zu mergesort variants...\n", ARRAY_LEN(ALGOS));

    test_null_and_trivial();
    test_exhaustive_small();
    test_structured_patterns();
    test_skewed_run_stacks();
    test_random_fuzz();

    if (g_checks_failed > 0) {
        fprintf(stderr, "FAILED: %zu / %zu checks failed.\n",
                g_checks_failed, g_checks_run);
        return EXIT_FAILURE;
    }

    printf("ALL PASSED: %zu checks succeeded across %zu algorithms.\n",
           g_checks_run, ARRAY_LEN(ALGOS));
    return EXIT_SUCCESS;
}