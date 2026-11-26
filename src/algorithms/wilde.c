#include "mergesort.h"
#include "merge.h"

static void sort_recursive(int *arr, size_t ini, size_t fim, size_t n) {
    if (n <= 1) {
        return;
    }

    size_t meio = ini + (n / 2) - 1;
    sort_recursive(arr, ini, meio, meio - ini + 1);
    sort_recursive(arr, meio + 1, fim, fim - meio);

    if (arr[meio] > arr[meio + 1]) {
        merge(arr, ini, meio + 1, fim);
    }
}

void mergesort_wilde(int *arr, size_t n) {
    if (arr == NULL || n <= 1) {
        return;
    }
    sort_recursive(arr, 0, n - 1, n);
}