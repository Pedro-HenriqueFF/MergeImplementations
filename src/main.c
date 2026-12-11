#include "mergesort.h"
#include "utils.h"
#include <stdio.h>

int main(void) {
    Elem teste[15];
    size_t n = sizeof(teste) / sizeof(teste[0]);
    for (size_t i = 0; i < n; i++) {
        teste[i] = elem_make((ElemKey)(n - i), (uint64_t)i);
    }

    mergesort_top_down(teste, n);
    print_array(teste, n);

    printf("Elem: %s (%zu B) | Sorted: %s\n",
           ELEM_TYPE_NAME, sizeof(Elem),
           is_sorted_stable(teste, n) ? "yes" : "no");
    return 0;
}