#ifndef POWERSORT_COMMON_H
#define POWERSORT_COMMON_H

#include "op_counts.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_RUN_STACK 64

#ifndef MIN_RUN
#define MIN_RUN 24
#endif

static inline void reverse_range(Elem *arr, size_t left, size_t right) {
    while (left < right) {
        Elem tmp = arr[left];
        arr[left] = arr[right];
        arr[right] = tmp;
        OP_ADD_MOVES(3);
        left++;
        right--;
    }
}

/* Scans the next maximal monotonic run starting at `start` and returns its
 * inclusive end index. Strictly decreasing runs are reversed in-place to
 * preserve stability. */
static inline size_t next_run(Elem *arr, size_t start, size_t n, int *was_reversed) {
    OP_INC_RUNS();
    size_t end = start;
    if (was_reversed) *was_reversed = 0;
    if (end + 1 >= n) return end;

    if (OP_CMP_LE(arr[end], arr[end + 1])) {
        end++;
        while (end + 1 < n && OP_CMP_LE(arr[end], arr[end + 1])) end++;
    } else {
        end++;
        while (end + 1 < n && OP_CMP_GT(arr[end], arr[end + 1])) end++;
        reverse_range(arr, start, end);
        if (was_reversed) *was_reversed = 1;
    }

    return end;
}

/* Stably extends the already-sorted prefix arr[start..sorted_end]
 * across arr[start..end] using insertion sort. */
static inline void insertion_sort_range(Elem *arr, size_t start, size_t sorted_end, size_t end) {
    for (size_t i = sorted_end + 1; i <= end; i++) {
        Elem key = arr[i];
        OP_ADD_MOVES(1);
        size_t j = i;
        while (j > start && OP_CMP_GT(arr[j - 1], key)) {
            arr[j] = arr[j - 1];
            OP_ADD_MOVES(1);
            j--;
        }
        arr[j] = key;
        OP_ADD_MOVES(1);
    }
}

/* Extends run [start..end] to at least `min_run` elements (clamped to n - 1). */
static inline size_t extend_run_k(Elem *arr, size_t start, size_t end,
                                  size_t n, size_t min_run) {
    if (min_run < 1) min_run = 1;
    size_t min_end = (n - start < min_run) ? (n - 1) : (start + min_run - 1);
    if (end < min_end) {
        insertion_sort_range(arr, start, end, min_end);
        return min_end;
    }
    return end;
}

/* Extends run [start..end] to at least MIN_RUN elements (clamped to n - 1). */
static inline size_t extend_run(Elem *arr, size_t start, size_t end, size_t n) {
    return extend_run_k(arr, start, end, n, MIN_RUN);
}

/* Computes the Munro & Wild node power between adjacent runs
 * [s1, s1+n1-1] and [s2, s2+n2-1] inside an array of total length n. */
static inline int node_power(size_t n, size_t s1, size_t n1, size_t s2, size_t n2) {
    int power = 0;
    uint64_t l = ((uint64_t)s1 << 1) + (uint64_t)n1;
    uint64_t r = ((uint64_t)s2 << 1) + (uint64_t)n2;

    while (1) {
        power++;
        if (l >= n) {
            l -= n;
            r -= n;
        } else if (r >= n) break;
        l <<= 1;
        r <<= 1;
    }

    return power;
}

/* Computes the most-significant differing bit (trie LCA height) between
 * two distinct fixed-point run indices. */
static inline int trie_msb(uint64_t i1, uint64_t i2) {
    assert(i1 != i2);
    return 63 - __builtin_clzll((unsigned long long)(i1 ^ i2));
}

#endif