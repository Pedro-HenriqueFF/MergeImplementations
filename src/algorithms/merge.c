#include "merge.h"
#include <stdlib.h>
#include <string.h>

void merge(int *arr, size_t pos1, size_t pos2, size_t end) {
    size_t size = end - pos1 + 1;
    int *mergevec = malloc(size * sizeof(int));
    if (!mergevec) {
        return;
    }

    size_t i = pos1;
    size_t j = pos2;
    size_t pos = 0;

    while (i < pos2 && j <= end) {
        if (arr[i] <= arr[j]) {
            mergevec[pos++] = arr[i++];
        } else {
            mergevec[pos++] = arr[j++];
        }
    }

    while (i < pos2) {
        mergevec[pos++] = arr[i++];
    }

    while (j <= end) {
        mergevec[pos++] = arr[j++];
    }

    memcpy(arr + pos1, mergevec, size * sizeof(int));
    free(mergevec);
}