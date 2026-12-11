#include "mergesort.h"
#include "merge.h"
#include "powersort_common.h"
#include <stdint.h>
#include <stdlib.h>

typedef struct {
    size_t start;
    int power;
} Run;

static void powersort_minrun_core(Elem *arr, size_t n, Elem *buf, size_t s1, size_t e1) {
    e1 = extend_run(arr, s1, e1, n);

    Run stack[MAX_RUN_STACK];
    size_t top = 0;

    while (e1 + 1 < n) {
        size_t s2 = e1 + 1;
        size_t e2 = extend_run(arr, s2, next_run(arr, s2, n, NULL), n);

        int p = node_power(n, s1, e1 - s1 + 1, s2, e2 - s2 + 1);

        while (top > 0 && stack[top - 1].power > p) {
            Run prev = stack[--top];
            merge_buffered_checked(arr, buf, prev.start, s1, e1);
            s1 = prev.start;
        }

        stack[top].start = s1;
        stack[top].power = p;
        top++;

        s1 = s2;
        e1 = e2;
    }

    while (top > 0) {
        Run prev = stack[--top];
        merge_buffered_checked(arr, buf, prev.start, s1, e1);
        s1 = prev.start;
    }
}

void mergesort_powersort_minrun(Elem *arr, size_t n) {
    if (arr == NULL || n <= 1) return;

    size_t s1 = 0;
    int reversed = 0;
    size_t e1 = next_run(arr, s1, n, &reversed);
    if (e1 + 1 >= n) return;

    if (n <= MIN_RUN) {
        insertion_sort_range(arr, s1, e1, n - 1);
        return;
    }

    Elem *buf = malloc((n / 2) * sizeof(Elem));
    if (buf == NULL) {
        if (reversed) reverse_range(arr, s1, e1);
        return;
    }

    powersort_minrun_core(arr, n, buf, s1, e1);
    free(buf);
}

void mergesort_powersort_minrun_buf(Elem *arr, size_t n, Elem *buf) {
    if (arr == NULL || n <= 1) return;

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

    powersort_minrun_core(arr, n, buf, s1, e1);
}