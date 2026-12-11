#ifndef UTILS_H
#define UTILS_H

#include "element.h"
#include <stdbool.h>
#include <stddef.h>

void print_array(const Elem *arr, size_t n);
bool is_sorted(const Elem *arr, size_t n);
bool is_sorted_stable(const Elem *arr, size_t n);

#endif