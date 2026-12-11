#include "merge.h"
//#include <stdlib.h>
#include <string.h>

#ifdef COUNT_OPS
OpCounts g_op_counts = {0, 0, 0, 0, 0};
#endif

/*
void merge(Elem *arr, size_t pos1, size_t pos2, size_t end) {
    if (pos1 >= pos2 || pos2 > end) return;

    size_t size = end - pos1 + 1;
    Elem *mergevec = malloc(size * sizeof(Elem));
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

    memcpy(arr + pos1, mergevec, size * sizeof(Elem));
    free(mergevec);
}
*/

void merge_buffered(Elem *arr, Elem *buf, size_t pos1, size_t pos2, size_t end) {
    if (pos1 >= pos2 || pos2 > end) return;

    size_t left_len = pos2 - pos1;
    size_t right_len = end - pos2 + 1;
    OP_ADD_MERGE(left_len + right_len);

    if (left_len <= right_len) {
        /* Copy smaller left run and merge left-to-right */
        memcpy(buf, arr + pos1, left_len * sizeof(Elem));
        OP_ADD_MOVES(left_len);

        size_t i = 0;
        size_t j = pos2;
        size_t k = pos1;

        while (i < left_len && j <= end) {
            if (OP_CMP_LE(buf[i], arr[j])) {
                arr[k++] = buf[i++];
            } else {
                arr[k++] = arr[j++];
            }
            OP_ADD_MOVES(1);
        }

        if (i < left_len) {
            memcpy(arr + k, buf + i, (left_len - i) * sizeof(Elem));
            OP_ADD_MOVES(left_len - i);
        }
    } else {
        /* Copy smaller right run and merge right-to-left */
        memcpy(buf, arr + pos2, right_len * sizeof(Elem));
        OP_ADD_MOVES(right_len);

        size_t i = pos2;      /* exclusive end of unread left run */
        size_t j = right_len; /* exclusive end of unread right run in buf */
        size_t k = end + 1;   /* exclusive end of write destination */

        while (i > pos1 && j > 0) {
            if (OP_CMP_GT(arr[i - 1], buf[j - 1])) {
                arr[--k] = arr[--i];
            } else {
                arr[--k] = buf[--j];
            }
            OP_ADD_MOVES(1);
        }

        if (j > 0) {
            memcpy(arr + pos1, buf, j * sizeof(Elem));
            OP_ADD_MOVES(j);
        }
    }
}