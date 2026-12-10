#ifndef MERGESORT_H
#define MERGESORT_H

#include <stddef.h>

typedef void (*sort_fn)(int *arr, size_t n);
typedef void (*sort_buf_fn)(int *arr, size_t n, int *buf);

/* Public self-allocating entry points. */
void mergesort_top_down(int *arr, size_t n);
void mergesort_wild(int *arr, size_t n);
void mergesort_powersort(int *arr, size_t n);
void mergesort_powersort_trie(int *arr, size_t n);
void mergesort_powersort_minrun(int *arr, size_t n);
void mergesort_powersort_trie_minrun(int *arr, size_t n);
void mergesort_powersort_trie_128bit(int *arr, size_t n);

/* Caller-buffered entry points.
 * `buf` must point to at least (n / 2) elements of scratch space. */
void mergesort_top_down_buf(int *arr, size_t n, int *buf);
void mergesort_wild_buf(int *arr, size_t n, int *buf);
void mergesort_powersort_buf(int *arr, size_t n, int *buf);
void mergesort_powersort_trie_buf(int *arr, size_t n, int *buf);
void mergesort_powersort_minrun_buf(int *arr, size_t n, int *buf);
void mergesort_powersort_trie_minrun_buf(int *arr, size_t n, int *buf);
void mergesort_powersort_trie_128bit_buf(int *arr, size_t n, int *buf);

#endif