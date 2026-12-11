#ifndef BENCH_DATASETS_H
#define BENCH_DATASETS_H

#include "element.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    DIST_RANDOM,
    DIST_SORTED,
    DIST_NEARLY_SORTED,
    DIST_REVERSED,
    DIST_FEW_UNIQUE,
    DIST_ALL_EQUAL,
    DIST_SORTED_TAIL,
    DIST_SAWTOOTH,
    DIST_ORGAN_PIPE,
    DIST_ROTATED,
    DIST_K_SORTED,
    DIST_INTERLEAVED
} Distribution;

typedef struct {
    const char *name;
    Distribution type;
} DatasetSpec;

typedef struct {
    uint64_t s[4];
} RngState;

void rng_seed(RngState *rng, uint64_t seed);
uint64_t rng_next_u64(RngState *rng);
int rng_next_int(RngState *rng);
size_t rng_bounded(RngState *rng, size_t bound);

bool is_stochastic_dist(Distribution dist);
void fill_array(Elem *arr, size_t n, Distribution dist, RngState *rng);
void fill_batch(Elem *batch, size_t n, size_t batch_count,
                Distribution dist, RngState *rng);

#endif