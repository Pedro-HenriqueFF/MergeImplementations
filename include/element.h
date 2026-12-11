#ifndef ELEMENT_H
#define ELEMENT_H

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if !defined(ELEM_TYPE_INT32) && !defined(ELEM_TYPE_PAIR64) && !defined(ELEM_TYPE_RECORD64)
#define ELEM_TYPE_INT32
#endif

static inline uint64_t elem_mix64(uint64_t x) {
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

#if defined(ELEM_TYPE_INT32)

#define ELEM_TYPE_NAME    "int32"
#define ELEM_HAS_ORIG_IDX 0
#define ELEM_KEY_MIN      INT32_MIN
#define ELEM_KEY_MAX      INT32_MAX

typedef int32_t ElemKey;
typedef int32_t Elem;

_Static_assert(sizeof(Elem) == 4, "int32 Elem must be 4 bytes");

#define ELEM_KEY(e) (e)

static inline Elem elem_make(ElemKey key, uint64_t orig_idx) {
    (void)orig_idx;
    return key;
}

static inline void elem_stamp_orig_idx(Elem *arr, size_t n) {
    (void)arr;
    (void)n;
}

static inline bool elem_equal(const Elem *a, const Elem *b) {
    return *a == *b;
}

static inline uint64_t elem_hash(const Elem *e) {
    return elem_mix64((uint64_t)(uint32_t)(*e));
}

static inline Elem elem_make_pattern(uint32_t tag) {
    int32_t val;
    memcpy(&val, &tag, sizeof(val));
    return val;
}

#elif defined(ELEM_TYPE_PAIR64)

#define ELEM_TYPE_NAME    "pair64"
#define ELEM_HAS_ORIG_IDX 1
#define ELEM_KEY_MIN      INT64_MIN
#define ELEM_KEY_MAX      INT64_MAX

typedef int64_t ElemKey;

typedef struct {
    int64_t key;
    uint64_t orig_idx;
} Elem;

_Static_assert(sizeof(Elem) == 16, "pair64 Elem must be 16 bytes");

#define ELEM_KEY(e) ((e).key)

static inline Elem elem_make(ElemKey key, uint64_t orig_idx) {
    Elem e;
    e.key = key;
    e.orig_idx = orig_idx;
    return e;
}

static inline void elem_stamp_orig_idx(Elem *arr, size_t n) {
    for (size_t i = 0; i < n; i++) {
        arr[i].orig_idx = (uint64_t)i;
    }
}

static inline bool elem_equal(const Elem *a, const Elem *b) {
    return a->key == b->key && a->orig_idx == b->orig_idx;
}

static inline uint64_t elem_hash(const Elem *e) {
    return elem_mix64((uint64_t)e->key)
         ^ elem_mix64(e->orig_idx ^ UINT64_C(0x517cc1b727220a95));
}

static inline Elem elem_make_pattern(uint32_t tag) {
    uint64_t pat = ((uint64_t)tag << 32) | (uint64_t)tag;
    Elem e;
    memcpy(&e.key, &pat, sizeof(e.key));
    e.orig_idx = ~pat;
    return e;
}

#elif defined(ELEM_TYPE_RECORD64)

#define ELEM_TYPE_NAME    "record64"
#define ELEM_HAS_ORIG_IDX 1
#define ELEM_KEY_MIN      INT64_MIN
#define ELEM_KEY_MAX      INT64_MAX

typedef int64_t ElemKey;

typedef struct {
    int64_t key;
    uint64_t orig_idx;
    uint64_t payload[6];
} Elem;

_Static_assert(sizeof(Elem) == 64, "record64 Elem must be 64 bytes");

#define ELEM_KEY(e) ((e).key)

static inline Elem elem_make(ElemKey key, uint64_t orig_idx) {
    Elem e;
    e.key = key;
    e.orig_idx = orig_idx;
    for (size_t k = 0; k < 6; k++) {
        e.payload[k] = orig_idx ^ (UINT64_C(0x9e3779b97f4a7c15) * (uint64_t)(k + 1));
    }
    return e;
}

static inline void elem_stamp_orig_idx(Elem *arr, size_t n) {
    for (size_t i = 0; i < n; i++) {
        arr[i].orig_idx = (uint64_t)i;
        for (size_t k = 0; k < 6; k++) {
            arr[i].payload[k] = (uint64_t)i
                              ^ (UINT64_C(0x9e3779b97f4a7c15) * (uint64_t)(k + 1));
        }
    }
}

static inline bool elem_equal(const Elem *a, const Elem *b) {
    return memcmp(a, b, sizeof(Elem)) == 0;
}

static inline uint64_t elem_hash(const Elem *e) {
    uint64_t h = elem_mix64((uint64_t)e->key)
               ^ elem_mix64(e->orig_idx ^ UINT64_C(0x517cc1b727220a95));
    for (size_t k = 0; k < 6; k++) {
        h ^= elem_mix64(e->payload[k] + (uint64_t)(k + 1) * UINT64_C(0x9e3779b97f4a7c15));
    }
    return h;
}

static inline Elem elem_make_pattern(uint32_t tag) {
    uint64_t pat = ((uint64_t)tag << 32) | (uint64_t)tag;
    Elem e;
    memcpy(&e.key, &pat, sizeof(e.key));
    e.orig_idx = ~pat;
    for (size_t k = 0; k < 6; k++) {
        e.payload[k] = pat ^ (UINT64_C(0x9e3779b97f4a7c15) * (uint64_t)(k + 1));
    }
    return e;
}

#else
#error "Unknown ELEM_TYPE"
#endif

#endif