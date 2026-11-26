#include "utils.h"
#include <stdio.h>

void print_array(const int *arr, size_t n) {
    for (size_t i = 0; i < n; i++) {
        printf("A[%zu] = %d\n", i, arr[i]);
    }
}

bool is_sorted(const int *arr, size_t n) {
    for (size_t i = 1; i < n; i++) {
        if (arr[i - 1] > arr[i]) {
            return false;
        }
    }
    return true;
}