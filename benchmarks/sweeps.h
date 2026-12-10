#ifndef BENCH_SWEEPS_H
#define BENCH_SWEEPS_H

#include "harness.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

void sweeps_print_list(FILE *out);
bool sweeps_is_valid_name(const char *name);

int sweeps_run(const Algorithm *algos, size_t algo_count,
               size_t base_idx, const char *sweep_name,
               size_t n, int num_seeds, size_t working_set_mb,
               AllocMode alloc_mode, const char *csv_path,
               const char *raw_csv_path);

#endif