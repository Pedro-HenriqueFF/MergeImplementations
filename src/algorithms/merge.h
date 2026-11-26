#ifndef MERGE_H
#define MERGE_H

#include <stddef.h>

/* Merges sorted subarrays arr[pos1..pos2-1] and arr[pos2..end]. */
void merge(int *arr, size_t pos1, size_t pos2, size_t end);

#endif