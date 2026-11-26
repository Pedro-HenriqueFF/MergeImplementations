#ifndef MERGESORT_H
#define MERGESORT_H

#include <stddef.h>

typedef void (*sort_fn)(int *arr, size_t n);

void mergesort_top_down(int *arr, size_t n);
void mergesort_wilde(int *arr, size_t n);

#endif