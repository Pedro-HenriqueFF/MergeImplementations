#include "mergesort.h"
#include "merge.h"
#include <stdlib.h>

static void sort_recursive(int *arr, int *buf, size_t ini, size_t fim) {
    if (ini >= fim) return;

    size_t meio = ini + (fim - ini) / 2;
    sort_recursive(arr, buf, ini, meio);
    sort_recursive(arr, buf, meio + 1, fim);

    if (OP_CMP_GT(arr[meio], arr[meio + 1])) {
        merge_buffered(arr, buf, ini, meio + 1, fim);
    }
}

void mergesort_wild(int *arr, size_t n) {
    if (arr == NULL || n <= 1) return;

    int *buf = malloc((n / 2) * sizeof(int));
    if (buf == NULL) return;

    sort_recursive(arr, buf, 0, n - 1);
    free(buf);
}

void mergesort_wild_buf(int *arr, size_t n, int *buf) {
    if (arr == NULL || n <= 1 || buf == NULL) return;

    sort_recursive(arr, buf, 0, n - 1);
}