#include "mergesort.h"
#include "utils.h"
#include <stdio.h>

int main(void) {
    int teste[] = {15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
    size_t n = sizeof(teste) / sizeof(teste[0]);

    mergesort_top_down(teste, n);
    print_array(teste, n);

    printf("Sorted: %s\n", is_sorted(teste, n) ? "yes" : "no");
    return 0;
}