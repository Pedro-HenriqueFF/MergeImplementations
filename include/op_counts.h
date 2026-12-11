#ifndef OP_COUNTS_H
#define OP_COUNTS_H

#include "element.h"
#include <stdint.h>

typedef struct {
    uint64_t comparisons;
    uint64_t moves;
    uint64_t merge_cost;
    uint64_t merges;
    uint64_t runs;
} OpCounts;

#ifdef COUNT_OPS

extern OpCounts g_op_counts;

static inline void op_counts_reset(void) {
    g_op_counts.comparisons = 0;
    g_op_counts.moves = 0;
    g_op_counts.merge_cost = 0;
    g_op_counts.merges = 0;
    g_op_counts.runs = 0;
}

static inline OpCounts op_counts_get(void) {
    return g_op_counts;
}

#define OP_CMP_LE(a, b) (g_op_counts.comparisons++, ELEM_KEY(a) <= ELEM_KEY(b))
#define OP_CMP_GT(a, b) (g_op_counts.comparisons++, ELEM_KEY(a) > ELEM_KEY(b))
#define OP_ADD_MOVES(k) (g_op_counts.moves += (uint64_t)(k))
#define OP_ADD_MERGE(cost)                          \
    do {                                            \
        g_op_counts.merge_cost += (uint64_t)(cost); \
        g_op_counts.merges++;                       \
    } while (0)
#define OP_INC_RUNS() (g_op_counts.runs++)

#else

static inline void op_counts_reset(void) {}

static inline OpCounts op_counts_get(void) {
    OpCounts zero = {0, 0, 0, 0, 0};
    return zero;
}

#define OP_CMP_LE(a, b)    (ELEM_KEY(a) <= ELEM_KEY(b))
#define OP_CMP_GT(a, b)    (ELEM_KEY(a) > ELEM_KEY(b))
#define OP_ADD_MOVES(k)    ((void)0)
#define OP_ADD_MERGE(cost) ((void)0)
#define OP_INC_RUNS()      ((void)0)

#endif

#endif