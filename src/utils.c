#include "utils.h"
#include <inttypes.h>
#include <stdio.h>

void print_array(const Elem *arr, size_t n) {
    for (size_t i = 0; i < n; i++) {
#if ELEM_HAS_ORIG_IDX
        printf("A[%zu] = (key=%" PRId64 ", orig_idx=%" PRIu64 ")\n",
               i, arr[i].key, arr[i].orig_idx);
#else
        printf("A[%zu] = %" PRId32 "\n", i, arr[i]);
#endif
    }
}

bool is_sorted(const Elem *arr, size_t n) {
    for (size_t i = 1; i < n; i++) {
        if (ELEM_KEY(arr[i - 1]) > ELEM_KEY(arr[i])) {
            return false;
        }
    }
    return true;
}

bool is_sorted_stable(const Elem *arr, size_t n) {
    for (size_t i = 1; i < n; i++) {
        if (ELEM_KEY(arr[i - 1]) > ELEM_KEY(arr[i])) {
            return false;
        }
#if ELEM_HAS_ORIG_IDX
        if (ELEM_KEY(arr[i - 1]) == ELEM_KEY(arr[i]) &&
            arr[i - 1].orig_idx >= arr[i].orig_idx) {
            return false;
        }
#endif
    }
    return true;
}