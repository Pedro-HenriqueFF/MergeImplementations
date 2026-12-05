#ifndef MERGESORT_H
#define MERGESORT_H

#include <stddef.h>

typedef void (*sort_fn)(int *arr, size_t n);

void mergesort_top_down(int *arr, size_t n);
void mergesort_wild(int *arr, size_t n);
void mergesort_powersort(int *arr, size_t n);
void mergesort_powersort_trie(int *arr, size_t n);
void mergesort_powersort_minrun(int *arr, size_t n);
void mergesort_powersort_trie_minrun(int *arr, size_t n);
void mergesort_powersort_trie_128bit(int *arr, size_t n);


#endif