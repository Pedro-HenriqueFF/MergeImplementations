#include "datasets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

__extension__ typedef unsigned __int128 u128_t;

static uint64_t splitmix64_next(uint64_t *state) {
    uint64_t z = (*state += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

static uint64_t rotl64(uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

void rng_seed(RngState *rng, uint64_t seed) {
    uint64_t sm = seed;
    rng->s[0] = splitmix64_next(&sm);
    rng->s[1] = splitmix64_next(&sm);
    rng->s[2] = splitmix64_next(&sm);
    rng->s[3] = splitmix64_next(&sm);
}

uint64_t rng_next_u64(RngState *rng) {
    const uint64_t result = rotl64(rng->s[1] * 5, 7) * 9;
    const uint64_t t = rng->s[1] << 17;

    rng->s[2] ^= rng->s[0];
    rng->s[3] ^= rng->s[1];
    rng->s[1] ^= rng->s[2];
    rng->s[0] ^= rng->s[3];

    rng->s[2] ^= t;
    rng->s[3] = rotl64(rng->s[3], 45);

    return result;
}

int rng_next_int(RngState *rng) {
    /* Non-negative 31-bit integer, matching rand() range */
    return (int)(rng_next_u64(rng) >> 33);
}

/* Unbiased bounded random integer in [0, bound) via Lemire's multiply-shift. */
size_t rng_bounded(RngState *rng, size_t bound) {
    if (bound <= 1) {
        return 0;
    }

    uint64_t s = (uint64_t)bound;
    u128_t m = (u128_t)rng_next_u64(rng) * (u128_t)s;
    uint64_t l = (uint64_t)m;
    if (l < s) {
        uint64_t t = (UINT64_C(0) - s) % s;
        while (l < t) {
            m = (u128_t)rng_next_u64(rng) * (u128_t)s;
            l = (uint64_t)m;
        }
    }
    return (size_t)(m >> 64);
}

bool is_stochastic_dist(Distribution dist) {
    switch (dist) {
        case DIST_RANDOM:
        case DIST_NEARLY_SORTED:
        case DIST_FEW_UNIQUE:
        case DIST_SORTED_TAIL:
        case DIST_K_SORTED:
            return true;
        default:
            return false;
    }
}

/* Recursively separates even/odd elements to maximize merge comparisons. */
static void make_interleaved(Elem *arr, Elem *tmp, size_t n) {
    if (n <= 1) {
        return;
    }

    size_t left_len = n / 2;
    size_t right_len = n - left_len;

    memcpy(tmp, arr, n * sizeof(Elem));

    for (size_t i = 0; i < left_len; i++) {
        arr[i] = tmp[2 * i + 1];
    }
    for (size_t i = 0; i < right_len; i++) {
        arr[left_len + i] = tmp[2 * i];
    }

    make_interleaved(arr, tmp, left_len);
    make_interleaved(arr + left_len, tmp, right_len);
}

void fill_array(Elem *arr, size_t n, Distribution dist, RngState *rng) {
    switch (dist) {
        case DIST_RANDOM:
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make(rng_next_int(rng), (uint64_t)i);
            }
            break;

        case DIST_SORTED:
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make((int)i, (uint64_t)i);
            }
            break;

        case DIST_NEARLY_SORTED:
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make((int)i, (uint64_t)i);
            }
            /* Swap ~2% of elements */
            if (n > 1) {
                for (size_t i = 0; i < n / 50; i++) {
                    size_t a = rng_bounded(rng, n);
                    size_t b = rng_bounded(rng, n);
                    Elem tmp = arr[a];
                    arr[a] = arr[b];
                    arr[b] = tmp;
                }
            }
            elem_stamp_orig_idx(arr, n);
            break;

        case DIST_REVERSED:
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make((int)(n - i), (uint64_t)i);
            }
            break;

        case DIST_FEW_UNIQUE:
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make((int)rng_bounded(rng, 10), (uint64_t)i);
            }
            break;

        case DIST_ALL_EQUAL:
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make(7, (uint64_t)i);
            }
            break;

        case DIST_SORTED_TAIL: {
            size_t split = (n * 95) / 100;
            for (size_t i = 0; i < split; i++) {
                arr[i] = elem_make((int)i, (uint64_t)i);
            }
            for (size_t i = split; i < n; i++) {
                arr[i] = (n > 0) ? elem_make((int)rng_bounded(rng, n), (uint64_t)i) : elem_make(0, (uint64_t)i);
            }
            break;
        }

        case DIST_SAWTOOTH: {
            size_t run = n / 20;
            if (run == 0) {
                run = 1;
            }
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make((int)(i % run), (uint64_t)i);
            }
            break;
        }

        case DIST_ORGAN_PIPE: {
            size_t half = n / 2;
            for (size_t i = 0; i < half; i++) {
                arr[i] = elem_make((int)i, (uint64_t)i);
            }
            for (size_t i = half; i < n; i++) {
                arr[i] = elem_make((int)(n - 1 - i), (uint64_t)i);
            }
            break;
        }

        case DIST_ROTATED: {
            size_t offset = n / 3;
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make((int)((i + offset) % n), (uint64_t)i);
            }
            break;
        }

        case DIST_K_SORTED: {
            const size_t k = 32;
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make((int)i, (uint64_t)i);
            }
            /* Fisher-Yates shuffle inside each block of size k */
            for (size_t start = 0; start < n; start += k) {
                size_t end = (start + k < n) ? (start + k) : n;
                for (size_t i = end - 1; i > start; i--) {
                    size_t j = start + rng_bounded(rng, i - start + 1);
                    Elem tmp = arr[i];
                    arr[i] = arr[j];
                    arr[j] = tmp;
                }
            }
            elem_stamp_orig_idx(arr, n);
            break;
        }

        case DIST_INTERLEAVED: {
            for (size_t i = 0; i < n; i++) {
                arr[i] = elem_make((int)i, (uint64_t)i);
            }
            Elem *tmp = malloc(n * sizeof(Elem));
            if (!tmp) {
                fprintf(stderr, "Memory allocation failed in DIST_INTERLEAVED (n=%zu)\n", n);
                exit(EXIT_FAILURE);
            }
            make_interleaved(arr, tmp, n);
            free(tmp);
            elem_stamp_orig_idx(arr, n);
            break;
        }
    }
}

void fill_batch(Elem *batch, size_t n, size_t batch_count,
                Distribution dist, RngState *rng) {
    if (is_stochastic_dist(dist)) {
        for (size_t b = 0; b < batch_count; b++) {
            fill_array(batch + b * n, n, dist, rng);
        }
    } else {
        fill_array(batch, n, dist, rng);
        const size_t arr_bytes = n * sizeof(Elem);
        for (size_t b = 1; b < batch_count; b++) {
            memcpy(batch + b * n, batch, arr_bytes);
        }
    }
}