#include "element.h"
#include "mergesort.h"
#include "utils.h"

#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARRAY_LEN(arr) (sizeof(arr) / sizeof((arr)[0]))

#define CANARY_LO_TAG  UINT32_C(0x5A5A5A5A)
#define CANARY_HI_TAG  UINT32_C(0xA5A5A5A5)
#define BUF_POISON_TAG UINT32_C(0x3C3C3C3C)

typedef struct {
    const char *name;
    sort_fn fn;
    sort_buf_fn fn_buf;
} TestAlgo;

static const TestAlgo ALGOS[] = {
    {"top_down",              mergesort_top_down,              mergesort_top_down_buf},
    {"wild",                  mergesort_wild,                  mergesort_wild_buf},
    {"powersort",             mergesort_powersort,             mergesort_powersort_buf},
    {"powersort_minrun",      mergesort_powersort_minrun,      mergesort_powersort_minrun_buf},
    {"powersort_trie",        mergesort_powersort_trie,        mergesort_powersort_trie_buf},
    {"powersort_trie_minrun", mergesort_powersort_trie_minrun, mergesort_powersort_trie_minrun_buf},
    {"powersort_trie_128bit", mergesort_powersort_trie_128bit, mergesort_powersort_trie_128bit_buf}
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

static ElemKey rand_key_full(uint64_t *rng) {
    uint64_t raw = splitmix64_next(rng);
#if ELEM_HAS_ORIG_IDX
    int64_t val;
    memcpy(&val, &raw, sizeof(val));
    return val;
#else
    uint32_t bits = (uint32_t)(raw >> 32);
    int32_t val;
    memcpy(&val, &bits, sizeof(val));
    return val;
#endif
}

static size_t rand_bounded(uint64_t *rng, size_t bound) {
    return (bound == 0) ? 0 : (size_t)(splitmix64_next(rng) % (uint64_t)bound);
}

/* Overflow-safe comparator for qsort reference.
 * For pair64/record64, breaks ties by orig_idx to produce the unique stable order. */
static int cmp_elem_ref(const void *a, const void *b) {
    const Elem *ea = (const Elem *)a;
    const Elem *eb = (const Elem *)b;
    ElemKey ka = ELEM_KEY(*ea);
    ElemKey kb = ELEM_KEY(*eb);
    if (ka != kb) {
        return (ka > kb) - (ka < kb);
    }
#if ELEM_HAS_ORIG_IDX
    return (ea->orig_idx > eb->orig_idx) - (ea->orig_idx < eb->orig_idx);
#else
    return 0;
#endif
}

static void verify_one_run(const char *algo_name, const char *mode_tag,
                           const char *case_name, const Elem *expected,
                           size_t n, const Elem *guarded,
                           const Elem *buf_guarded, size_t buf_len) {
    const Elem canary_lo = elem_make_pattern(CANARY_LO_TAG);
    const Elem canary_hi = elem_make_pattern(CANARY_HI_TAG);
    const Elem *arr = guarded + 1;
    bool ok = true;

    if (!elem_equal(&guarded[0], &canary_lo)) {
        fprintf(stderr, "FAIL [%s:%s] %s (n=%zu): underflow write before arr[0]\n",
                algo_name, mode_tag, case_name, n);
        ok = false;
    }
    if (!elem_equal(&guarded[n + 1], &canary_hi)) {
        fprintf(stderr, "FAIL [%s:%s] %s (n=%zu): overflow write past arr[n-1]\n",
                algo_name, mode_tag, case_name, n);
        ok = false;
    }
    if (buf_guarded != NULL) {
        if (!elem_equal(&buf_guarded[0], &canary_lo)) {
            fprintf(stderr, "FAIL [%s:%s] %s (n=%zu): scratch underflow before buf[0]\n",
                    algo_name, mode_tag, case_name, n);
            ok = false;
        }
        if (!elem_equal(&buf_guarded[buf_len + 1], &canary_hi)) {
            fprintf(stderr, "FAIL [%s:%s] %s (n=%zu): scratch overflow past buf[%zu]\n",
                    algo_name, mode_tag, case_name, n, buf_len);
            ok = false;
        }
    }
    if (ok && !is_sorted_stable(arr, n)) {
        fprintf(stderr, "FAIL [%s:%s] %s (n=%zu): output is not stably sorted\n",
                algo_name, mode_tag, case_name, n);
        ok = false;
    }
    if (ok && n > 0 && memcmp(arr, expected, n * sizeof(Elem)) != 0) {
        size_t bad = 0;
        while (bad < n && elem_equal(&arr[bad], &expected[bad])) {
            bad++;
        }
        fprintf(stderr,
                "FAIL [%s:%s] %s (n=%zu): mismatch at idx %zu (got key=%" PRId64 ", expected key=%" PRId64 ")\n",
                algo_name, mode_tag, case_name, n, bad,
                (int64_t)ELEM_KEY(arr[bad]), (int64_t)ELEM_KEY(expected[bad]));
        ok = false;
    }

    if (!ok) g_checks_failed++;
}

/* Verifies all algorithms against one input case using canaries + stable qsort reference. */
static void verify_all_algos(const char *case_name, const Elem *input, size_t n) {
    Elem *stamped = NULL;
    Elem *expected = NULL;
    if (n > 0) {
        stamped = malloc(n * sizeof(Elem));
        expected = malloc(n * sizeof(Elem));
        if (!stamped || !expected) {
            fprintf(stderr, "OOM allocating reference buffers (n=%zu)\n", n);
            free(stamped);
            free(expected);
            exit(EXIT_FAILURE);
        }
        memcpy(stamped, input, n * sizeof(Elem));
        elem_stamp_orig_idx(stamped, n);
        memcpy(expected, stamped, n * sizeof(Elem));
        if (n > 1) qsort(expected, n, sizeof(Elem), cmp_elem_ref);
    }

    size_t buf_len = n / 2;
    Elem *guarded = malloc((n + 2) * sizeof(Elem));
    Elem *buf_guarded = malloc((buf_len + 2) * sizeof(Elem));
    if (!guarded || !buf_guarded) {
        fprintf(stderr, "OOM allocating guarded buffers (n=%zu)\n", n);
        free(guarded);
        free(buf_guarded);
        free(stamped);
        free(expected);
        exit(EXIT_FAILURE);
    }

    const Elem canary_lo = elem_make_pattern(CANARY_LO_TAG);
    const Elem canary_hi = elem_make_pattern(CANARY_HI_TAG);
    const Elem poison = elem_make_pattern(BUF_POISON_TAG);

    for (size_t a = 0; a < ARRAY_LEN(ALGOS); a++) {
        /* 1. Public self-allocating wrapper */
        guarded[0] = canary_lo;
        guarded[n + 1] = canary_hi;
        if (n > 0) memcpy(guarded + 1, stamped, n * sizeof(Elem));

        ALGOS[a].fn(guarded + 1, n);
        g_checks_run++;
        verify_one_run(ALGOS[a].name, "internal", case_name, expected, n,
                       guarded, NULL, 0);

        /* 2. Caller-buffered entry point with canary-guarded, poisoned scratch */
        guarded[0] = canary_lo;
        guarded[n + 1] = canary_hi;
        if (n > 0) memcpy(guarded + 1, stamped, n * sizeof(Elem));

        buf_guarded[0] = canary_lo;
        for (size_t i = 0; i < buf_len; i++) {
            buf_guarded[i + 1] = poison;
        }
        buf_guarded[buf_len + 1] = canary_hi;

        ALGOS[a].fn_buf(guarded + 1, n, (buf_len > 0) ? (buf_guarded + 1) : NULL);
        g_checks_run++;
        verify_one_run(ALGOS[a].name, "buf", case_name, expected, n,
                       guarded, buf_guarded, buf_len);
    }

    free(buf_guarded);
    free(guarded);
    free(stamped);
    free(expected);
}

/* 1. NULL and trivial sizes */
static void test_null_and_trivial(void) {
    for (size_t a = 0; a < ARRAY_LEN(ALGOS); a++) {
        ALGOS[a].fn(NULL, 0);
        ALGOS[a].fn(NULL, 10);
        ALGOS[a].fn_buf(NULL, 0, NULL);
        ALGOS[a].fn_buf(NULL, 10, NULL);

        /* Passing NULL scratch on a multi-run array must safely no-op without UB. */
        Elem probe[30];
        for (size_t i = 0; i < 30; i++) {
            probe[i] = elem_make((ElemKey)((i % 2 == 0) ? (30 - i) : i), (uint64_t)i);
        }
        ALGOS[a].fn_buf(probe, 30, NULL);
        g_checks_run += 5;
    }

    Elem dummy = elem_make(42, 0);
    verify_all_algos("empty", &dummy, 0);
    verify_all_algos("single", &dummy, 1);

    Elem two_sorted[2]   = {elem_make(1, 0), elem_make(2, 1)};
    Elem two_reversed[2] = {elem_make(2, 0), elem_make(1, 1)};
    Elem two_equal[2]    = {elem_make(7, 0), elem_make(7, 1)};
    Elem two_extremes[2] = {elem_make(ELEM_KEY_MAX, 0), elem_make(ELEM_KEY_MIN, 1)};
    verify_all_algos("two_sorted", two_sorted, 2);
    verify_all_algos("two_reversed", two_reversed, 2);
    verify_all_algos("two_equal", two_equal, 2);
    verify_all_algos("two_extremes", two_extremes, 2);
}

/* 2. Exhaustive permutations for n = 1..5 */
static void permute_and_test(Elem *arr, size_t n, size_t pos) {
    if (pos == n) {
        verify_all_algos("exhaustive_perm", arr, n);
        return;
    }
    for (size_t i = pos; i < n; i++) {
        Elem tmp = arr[pos];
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
        Elem arr[5];
        for (size_t i = 0; i < n; i++) {
            arr[i] = elem_make((ElemKey)i, (uint64_t)i);
        }
        permute_and_test(arr, n, 0);
    }

    /* All 2^6 = 64 binary sequences of length 6 */
    for (unsigned mask = 0; mask < (1U << 6); mask++) {
        Elem arr[6];
        for (size_t i = 0; i < 6; i++) {
            arr[i] = elem_make((ElemKey)((mask >> i) & 1U), (uint64_t)i);
        }
        verify_all_algos("all_binary_6", arr, 6);
    }

    /* All 3^4 = 81 ternary sequences of length 4 (stresses equal + reversal runs) */
    for (unsigned code = 0; code < 81U; code++) {
        Elem arr[4];
        unsigned x = code;
        for (size_t i = 0; i < 4; i++) {
            arr[i] = elem_make((ElemKey)((int)(x % 3U) - 1), (uint64_t)i);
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
        Elem *arr = malloc(n * sizeof(Elem));
        if (!arr) {
            fprintf(stderr, "OOM in test_structured_patterns\n");
            exit(EXIT_FAILURE);
        }

        /* Sorted */
        for (size_t i = 0; i < n; i++) arr[i] = elem_make((ElemKey)i, (uint64_t)i);
        verify_all_algos("sorted", arr, n);

        /* Strictly reversed */
        for (size_t i = 0; i < n; i++) arr[i] = elem_make((ElemKey)(n - i), (uint64_t)i);
        verify_all_algos("reversed", arr, n);

        /* All equal */
        for (size_t i = 0; i < n; i++) arr[i] = elem_make(-12345, (uint64_t)i);
        verify_all_algos("all_equal", arr, n);

        /* Alternating extremes */
        for (size_t i = 0; i < n; i++) {
            arr[i] = elem_make((i % 2 == 0) ? ELEM_KEY_MAX : ELEM_KEY_MIN, (uint64_t)i);
        }
        verify_all_algos("alt_extremes", arr, n);

        /* Plateau-drop pattern (tests strictly decreasing vs non-decreasing runs) */
        for (size_t i = 0; i < n; i++) {
            size_t m = i % 6;
            ElemKey k = (m < 2) ? 5 : (m < 4) ? (ElemKey)(5 - (int)(m - 1)) : 1;
            arr[i] = elem_make(k, (uint64_t)i);
        }
        verify_all_algos("plateau_drop", arr, n);

        /* Ascending sawtooth */
        size_t period = (n >= 10) ? (n / 7) : 2;
        for (size_t i = 0; i < n; i++) arr[i] = elem_make((ElemKey)(i % period), (uint64_t)i);
        verify_all_algos("sawtooth_asc", arr, n);

        /* Descending sawtooth */
        for (size_t i = 0; i < n; i++) {
            arr[i] = elem_make((ElemKey)(period - (i % period)), (uint64_t)i);
        }
        verify_all_algos("sawtooth_desc", arr, n);

        /* Organ pipe */
        size_t half = n / 2;
        for (size_t i = 0; i < half; i++) arr[i] = elem_make((ElemKey)i, (uint64_t)i);
        for (size_t i = half; i < n; i++) {
            arr[i] = elem_make((ElemKey)(n - 1 - i), (uint64_t)i);
        }
        verify_all_algos("organ_pipe", arr, n);

        /* Rotated */
        size_t rot = n / 3;
        for (size_t i = 0; i < n; i++) arr[i] = elem_make((ElemKey)((i + rot) % n), (uint64_t)i);
        verify_all_algos("rotated", arr, n);

        free(arr);
    }
}

/* 4. Adversarial alternating short/long runs to exercise deep Powersort stacks */
static void test_skewed_run_stacks(void) {
    const size_t n = 10000;
    Elem *arr = malloc(n * sizeof(Elem));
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
                arr[pos + i] = elem_make((ElemKey)(n - i * 2), (uint64_t)(pos + i));
            }
        } else {
            /* Non-decreasing run */
            for (size_t i = 0; i < len; i++) {
                arr[pos + i] = elem_make((ElemKey)(i * 2), (uint64_t)(pos + i));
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
        Elem *arr = (n > 0) ? malloc(n * sizeof(Elem)) : NULL;
        if (n > 0 && !arr) {
            fprintf(stderr, "OOM in test_random_fuzz\n");
            exit(EXIT_FAILURE);
        }

        int mode = trial % 4;
        for (size_t i = 0; i < n; i++) {
            ElemKey k;
            if (mode == 0) {
                k = rand_key_full(&rng);
            } else if (mode == 1) {
                k = (ElemKey)((int)rand_bounded(&rng, 3) - 1);
            } else if (mode == 2) {
                k = (ElemKey)rand_bounded(&rng, 16);
            } else {
                const ElemKey extremes[] = {
                    ELEM_KEY_MIN, ELEM_KEY_MIN + 1, -1, 0, 1,
                    ELEM_KEY_MAX - 1, ELEM_KEY_MAX
                };
                k = extremes[rand_bounded(&rng, ARRAY_LEN(extremes))];
            }
            arr[i] = elem_make(k, (uint64_t)i);
        }

        verify_all_algos("random_small_fuzz", arr, n);
        free(arr);
    }

    /* Larger random arrays (prime, power-of-2, odd) */
    const size_t large_sizes[] = {10000, 32768, 50003, 65535, 65536, 65537};
    for (size_t s = 0; s < ARRAY_LEN(large_sizes); s++) {
        size_t n = large_sizes[s];
        Elem *arr = malloc(n * sizeof(Elem));
        if (!arr) {
            fprintf(stderr, "OOM in large fuzz\n");
            exit(EXIT_FAILURE);
        }

        for (size_t i = 0; i < n; i++) {
            arr[i] = elem_make(rand_key_full(&rng), (uint64_t)i);
        }
        verify_all_algos("random_large_full", arr, n);

        for (size_t i = 0; i < n; i++) {
            arr[i] = elem_make((ElemKey)rand_bounded(&rng, 10), (uint64_t)i);
        }
        verify_all_algos("random_large_dups", arr, n);

        free(arr);
    }
}

/* 6. Parameterized MIN_RUN sweep entry points (min_run = 1, 8, 16, 32, 48, 64) */
static void test_minrun_variants(void) {
    const size_t minruns[] = {1, 8, 16, 32, 48, 64};
    const size_t sizes[] = {0, 1, 7, 16, 24, 32, 64, 65, 257};
    uint64_t rng = UINT64_C(0xCAFEBABE12345678);

    const Elem canary_lo = elem_make_pattern(CANARY_LO_TAG);
    const Elem canary_hi = elem_make_pattern(CANARY_HI_TAG);
    const Elem poison = elem_make_pattern(BUF_POISON_TAG);

    for (size_t s = 0; s < ARRAY_LEN(sizes); s++) {
        size_t n = sizes[s];
        size_t buf_len = n / 2;

        Elem *input = (n > 0) ? malloc(n * sizeof(Elem)) : NULL;
        Elem *expected = (n > 0) ? malloc(n * sizeof(Elem)) : NULL;
        Elem *guarded = malloc((n + 2) * sizeof(Elem));
        Elem *buf_guarded = malloc((buf_len + 2) * sizeof(Elem));
        if ((n > 0 && (!input || !expected)) || !guarded || !buf_guarded) {
            fprintf(stderr, "OOM in test_minrun_variants\n");
            exit(EXIT_FAILURE);
        }

        for (size_t i = 0; i < n; i++) {
            input[i] = elem_make((ElemKey)rand_bounded(&rng, 16), (uint64_t)i);
        }
        if (n > 0) {
            memcpy(expected, input, n * sizeof(Elem));
            if (n > 1) qsort(expected, n, sizeof(Elem), cmp_elem_ref);
        }

        for (size_t m = 0; m < ARRAY_LEN(minruns); m++) {
            size_t k = minruns[m];
            char tag[32];
            snprintf(tag, sizeof(tag), "minrun_k=%zu", k);

            for (int variant = 0; variant < 2; variant++) {
                const char *name = (variant == 0) ? "powersort_minrun_k" : "powersort_trie_minrun_k";

                /* Self-allocating */
                guarded[0] = canary_lo;
                guarded[n + 1] = canary_hi;
                if (n > 0) memcpy(guarded + 1, input, n * sizeof(Elem));
                if (variant == 0) {
                    mergesort_powersort_minrun_k(guarded + 1, n, k);
                } else {
                    mergesort_powersort_trie_minrun_k(guarded + 1, n, k);
                }
                g_checks_run++;
                verify_one_run(name, "internal", tag, expected, n, guarded, NULL, 0);

                /* Caller-buffered */
                guarded[0] = canary_lo;
                guarded[n + 1] = canary_hi;
                if (n > 0) memcpy(guarded + 1, input, n * sizeof(Elem));
                buf_guarded[0] = canary_lo;
                for (size_t i = 0; i < buf_len; i++) buf_guarded[i + 1] = poison;
                buf_guarded[buf_len + 1] = canary_hi;
                if (variant == 0) {
                    mergesort_powersort_minrun_k_buf(guarded + 1, n,
                                                     (buf_len > 0) ? (buf_guarded + 1) : NULL, k);
                } else {
                    mergesort_powersort_trie_minrun_k_buf(guarded + 1, n,
                                                          (buf_len > 0) ? (buf_guarded + 1) : NULL, k);
                }
                g_checks_run++;
                verify_one_run(name, "buf", tag, expected, n, guarded, buf_guarded, buf_len);
            }
        }

        free(buf_guarded);
        free(guarded);
        free(expected);
        free(input);
    }
}

int main(void) {
    printf("Running unit tests for %zu mergesort variants [elem=%s, %zu B, stability=%s]...\n",
           ARRAY_LEN(ALGOS), ELEM_TYPE_NAME, sizeof(Elem),
           ELEM_HAS_ORIG_IDX ? "verified" : "n/a");

    test_null_and_trivial();
    test_exhaustive_small();
    test_structured_patterns();
    test_skewed_run_stacks();
    test_random_fuzz();
    test_minrun_variants();

    if (g_checks_failed > 0) {
        fprintf(stderr, "FAILED: %zu / %zu checks failed.\n",
                g_checks_failed, g_checks_run);
        return EXIT_FAILURE;
    }

    printf("ALL PASSED: %zu checks succeeded across %zu algorithms.\n",
           g_checks_run, ARRAY_LEN(ALGOS));
    return EXIT_SUCCESS;
}