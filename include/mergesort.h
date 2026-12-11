#ifndef MERGESORT_H
#define MERGESORT_H

#include "element.h"
#include <stddef.h>

typedef void (*sort_fn)(Elem *arr, size_t n);
typedef void (*sort_buf_fn)(Elem *arr, size_t n, Elem *buf);

/* Public self-allocating entry points. */
void mergesort_top_down(Elem *arr, size_t n);
void mergesort_wild(Elem *arr, size_t n);
void mergesort_powersort(Elem *arr, size_t n);
void mergesort_powersort_trie(Elem *arr, size_t n);
void mergesort_powersort_minrun(Elem *arr, size_t n);
void mergesort_powersort_trie_minrun(Elem *arr, size_t n);
void mergesort_powersort_trie_128bit(Elem *arr, size_t n);

/* Caller-buffered entry points.
 * `buf` must point to at least (n / 2) elements of scratch space. */
void mergesort_top_down_buf(Elem *arr, size_t n, Elem *buf);
void mergesort_wild_buf(Elem *arr, size_t n, Elem *buf);
void mergesort_powersort_buf(Elem *arr, size_t n, Elem *buf);
void mergesort_powersort_trie_buf(Elem *arr, size_t n, Elem *buf);
void mergesort_powersort_minrun_buf(Elem *arr, size_t n, Elem *buf);
void mergesort_powersort_trie_minrun_buf(Elem *arr, size_t n, Elem *buf);
void mergesort_powersort_trie_128bit_buf(Elem *arr, size_t n, Elem *buf);

/* Parameterized MIN_RUN entry points (for MIN_RUN calibration sweeps). */
void mergesort_powersort_minrun_k(Elem *arr, size_t n, size_t min_run);
void mergesort_powersort_minrun_k_buf(Elem *arr, size_t n, Elem *buf, size_t min_run);
void mergesort_powersort_trie_minrun_k(Elem *arr, size_t n, size_t min_run);
void mergesort_powersort_trie_minrun_k_buf(Elem *arr, size_t n, Elem *buf, size_t min_run);

#endif