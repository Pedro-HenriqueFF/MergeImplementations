#ifndef MERGE_H
#define MERGE_H

#include <stddef.h>

/* Merges sorted subarrays arr[pos1..pos2-1] and arr[pos2..end]. */
void merge(int *arr, size_t pos1, size_t pos2, size_t end);

/* Merges arr[pos1..pos2-1] and arr[pos2..end] using caller-provided scratch
 * space `buf` of length at least min(pos2 - pos1, end - pos2 + 1). */
void merge_buffered(int *arr, int *buf, size_t pos1, size_t pos2, size_t end);

#endif