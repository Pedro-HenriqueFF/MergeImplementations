#include "mergesort.h"
#include "merge.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

#define MAX_RUN_STACK 64
#define MIN_RUN 24

typedef struct {
    size_t start;
    int lca;
} Run;

static void reverse_range(int *arr, size_t left, size_t right) {
    while (left < right) {
        int tmp = arr[left];
        arr[left] = arr[right];
        arr[right] = tmp;
        left++;
        right--;
    }
}

/* Scans the next maximal monotonic run starting at `start` and returns its
 * inclusive end index. Strictly decreasing runs are reversed in-place to
 * preserve stability. */
static size_t next_run(int *arr, size_t start, size_t n, int *was_reversed) {
    size_t end = start;
    if (was_reversed) *was_reversed = 0;
    if (end + 1 >= n) return end;

    if (arr[end] <= arr[end + 1]) {
        end++;
        while (end + 1 < n && arr[end] <= arr[end + 1]) end++;
    } else {
        end++;
        while (end + 1 < n && arr[end] > arr[end + 1]) end++;
        reverse_range(arr, start, end);
        if (was_reversed) *was_reversed = 1;
    }

    return end;
}

/* Stably extends the already-sorted prefix arr[start..sorted_end]
 * across arr[start..end] using insertion sort. */
static void insertion_sort_range(int *arr, size_t start, size_t sorted_end, size_t end) {
    for (size_t i = sorted_end + 1; i <= end; i++) {
        int key = arr[i];
        size_t j = i;
        while (j > start && arr[j - 1] > key) {
            arr[j] = arr[j - 1];
            j--;
        }
        arr[j] = key;
    }
}

/* Extends run [start..end] to at least MIN_RUN elements (clamped to n - 1). */
static size_t extend_run(int *arr, size_t start, size_t end, size_t n) {
    size_t min_end = (n - start < MIN_RUN) ? (n - 1) : (start + MIN_RUN - 1);
    if (end < min_end) {
        insertion_sort_range(arr, start, end, min_end);
        return min_end;
    }
    return end;
}

/* Computes a fixed-point node index of run [s1, s2) using a precomputed
 * reciprocal inv = ceil(2^62 / n). */
static inline uint64_t node_index(uint64_t inv, uint64_t s1, uint64_t s2) {
    //return ((s1 + s2) << 31) / n;
    return (s1 + s2) * inv;
}

static int MSB(uint64_t i1, uint64_t i2) {
    assert(i1 != i2);
    return 63 - __builtin_clzll((unsigned long long)(i1 ^ i2));
}

static void powersort_trie_minrun_core(int *arr, size_t n, int *buf, size_t s1, size_t e1) {
    e1 = extend_run(arr, s1, e1, n);

    Run stack[MAX_RUN_STACK];
    size_t top = 0;
    //size_t k = (size_t)(64 - __builtin_clzll((unsigned long long)(n - 1)));
    uint64_t n64 = (uint64_t)n;
    uint64_t inv = ((UINT64_C(1) << 62) + n64 - 1) / n64;

    uint64_t i1 = node_index(inv, (uint64_t)s1, (uint64_t)(e1 + 1));

    while (e1 + 1 < n) {
        size_t s2 = e1 + 1;
        size_t e2 = extend_run(arr, s2, next_run(arr, s2, n, NULL), n);

        uint64_t i2 = node_index(inv, (uint64_t)s2, (uint64_t)(e2 + 1));
        int l = MSB(i1, i2); /* MSB between i_y and i_z */

        while (top > 0 && stack[top - 1].lca < l) {
            Run prev = stack[--top];
            merge_buffered_checked(arr, buf, prev.start, s1, e1);
            s1 = prev.start;
        }

        stack[top].start = s1;
        stack[top].lca = l;
        top++;

        s1 = s2;
        e1 = e2;
        i1 = i2;
    }

    while (top > 0) {
        Run prev = stack[--top];
        merge_buffered_checked(arr, buf, prev.start, s1, e1);
        s1 = prev.start;
    }
}

void mergesort_powersort_trie_minrun(int *arr, size_t n) {
    if (arr == NULL || n <= 1) return;

    /* 64-bit shifted division overflows / collides above n = 2^32;
     * transparently fall back to bit-loop Powersort with MIN_RUN. */
    if ((uint64_t)n > (UINT64_C(1) << 32)) {
        mergesort_powersort_minrun(arr, n);
        return;
    }

    size_t s1 = 0;
    int reversed = 0;
    size_t e1 = next_run(arr, s1, n, &reversed);
    if (e1 + 1 >= n) return;

    if (n <= MIN_RUN) {
        insertion_sort_range(arr, s1, e1, n - 1);
        return;
    }

    int *buf = malloc((n / 2) * sizeof(int));
    if (buf == NULL) {
        if (reversed) reverse_range(arr, s1, e1);
        return;
    }

    powersort_trie_minrun_core(arr, n, buf, s1, e1);
    free(buf);
}

void mergesort_powersort_trie_minrun_buf(int *arr, size_t n, int *buf) {
    if (arr == NULL || n <= 1) return;

    /* 64-bit shifted division overflows / collides above n = 2^32;
     * transparently fall back to bit-loop Powersort with MIN_RUN. */
    if ((uint64_t)n > (UINT64_C(1) << 32)) {
        mergesort_powersort_minrun_buf(arr, n, buf);
        return;
    }

    size_t s1 = 0;
    int reversed = 0;
    size_t e1 = next_run(arr, s1, n, &reversed);
    if (e1 + 1 >= n) return;

    if (n <= MIN_RUN) {
        insertion_sort_range(arr, s1, e1, n - 1);
        return;
    }

    if (buf == NULL) {
        if (reversed) reverse_range(arr, s1, e1);
        return;
    }

    powersort_trie_minrun_core(arr, n, buf, s1, e1);
}