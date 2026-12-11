#ifndef MERGE_H
#define MERGE_H

#include "op_counts.h"
#include <stddef.h>

/* Merges sorted subarrays arr[pos1..pos2-1] and arr[pos2..end]. */
//void merge(Elem *arr, size_t pos1, size_t pos2, size_t end);

/* Merges arr[pos1..pos2-1] and arr[pos2..end] using caller-provided scratch
 * space `buf` of length at least min(pos2 - pos1, end - pos2 + 1). */
void merge_buffered(Elem *arr, Elem *buf, size_t pos1, size_t pos2, size_t end);

/* Adaptive wrapper: skips the merge (and call overhead) when the two adjacent
 * runs are already in non-decreasing order. */
static inline void merge_buffered_checked(Elem *arr, Elem *buf,
                                          size_t pos1, size_t pos2, size_t end) {
    if (pos1 >= pos2 || pos2 > end) return;
    if (OP_CMP_LE(arr[pos2 - 1], arr[pos2])) return;
    merge_buffered(arr, buf, pos1, pos2, end);
}

#endif