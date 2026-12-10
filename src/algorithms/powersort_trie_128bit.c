#include "mergesort.h"
#include "merge.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

#define MAX_RUN_STACK 64

__extension__ typedef unsigned __int128 u128_t;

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

/* Computes a fixed-point node index of run [s1, s2) using a precomputed
 * normalized reciprocal inv = ceil(2^(63 + k) / n), where k = floor(log2(n)). */
static inline uint64_t node_index(uint64_t inv, int shift, uint64_t s1, uint64_t s2) {
    //return (uint64_t)((((u128_t)s1 + (u128_t)s2) << 63) / n);
    return (uint64_t)(((u128_t)(s1 + s2) * inv) >> shift);
}

static int MSB(uint64_t i1, uint64_t i2) {
    assert(i1 != i2);
    return 63 - __builtin_clzll((unsigned long long)(i1 ^ i2));
}

static void powersort_trie_128bit_core(int *arr, size_t n, int *buf, size_t s1, size_t e1) {
    Run stack[MAX_RUN_STACK];
    size_t top = 0;
    //size_t k = (size_t)(64 - __builtin_clzll((unsigned long long)(n - 1)));
    uint64_t n64 = (uint64_t)n;
    assert(n64 >= 2);
    int k = 63 - __builtin_clzll((unsigned long long)n64);
    uint64_t inv = (uint64_t)((((u128_t)1 << (63 + k)) + (u128_t)(n64 - 1)) / n64);

    uint64_t i1 = node_index(inv, k, (uint64_t)s1, (uint64_t)(e1 + 1));

    while (e1 + 1 < n) {
        size_t s2 = e1 + 1;
        size_t e2 = next_run(arr, s2, n, NULL);

        uint64_t i2 = node_index(inv, k, (uint64_t)s2, (uint64_t)(e2 + 1));
        int l = MSB(i1, i2);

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

void mergesort_powersort_trie_128bit(int *arr, size_t n) {
    if (arr == NULL || n <= 1) return;

    size_t s1 = 0;
    int reversed = 0;
    size_t e1 = next_run(arr, s1, n, &reversed);
    if (e1 + 1 >= n) return;

    int *buf = malloc((n / 2) * sizeof(int));
    if (buf == NULL) {
        if (reversed) reverse_range(arr, s1, e1);
        return;
    }

    powersort_trie_128bit_core(arr, n, buf, s1, e1);
    free(buf);
}

void mergesort_powersort_trie_128bit_buf(int *arr, size_t n, int *buf) {
    if (arr == NULL || n <= 1) return;

    size_t s1 = 0;
    int reversed = 0;
    size_t e1 = next_run(arr, s1, n, &reversed);
    if (e1 + 1 >= n) return;

    if (buf == NULL) {
        if (reversed) reverse_range(arr, s1, e1);
        return;
    }

    powersort_trie_128bit_core(arr, n, buf, s1, e1);
}