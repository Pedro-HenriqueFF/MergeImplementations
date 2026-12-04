# MergeImplementations

For practical tests with mergesort implementations.

## Mergesort Variants & Benchmarking Harness

A C implementation and rigorous benchmarking suite for comparing classical and adaptive mergesort variants—including Top-Down Mergesort, Wild's adaptive check, Powersort, and a Trie/LCA-based Powersort variant.

---

## Implemented Algorithms

All variants share a common `void (*sort_fn)(int *arr, size_t n)` signature and use a shared half-size auxiliary buffer (`merge_buffered`) that copies the smaller of the two runs before merging.

| CLI Name | Function | Description |
| :--- | :--- | :--- |
| `top_down` | `mergesort_top_down` | Classic recursive top-down mergesort. |
| `wild` | `mergesort_wild` | Top-down mergesort that skips merging when `arr[mid] <= arr[mid + 1]`. |
| `powersort` | `mergesort_powersort` | Adaptive natural mergesort (Munro & Wild) using optimal merge-tree node powers. |
| `powersort_trie` | `mergesort_powersort_trie` | Powersort variant computing merge priorities via trie node indices and `__builtin_clzll` LCA. |

---

## Project Structure

```text
.
├── Makefile
├── include/
│   ├── merge.h
│   ├── mergesort.h
│   └── utils.h
├── src/
│   ├── main.c
│   ├── utils.c
│   └── algorithms/
│       ├── merge.c
│       ├── powersort.c
│       ├── powersort_trie.c
│       ├── top_down.c
│       └── wild.c
├── tests/
│   └── test_sort.c
└── benchmarks/
    ├── bench_runner.c   # CLI, timing loop, interleaved execution, table output
    ├── datasets.h/.c    # xoshiro256** PRNG & 12 input distributions
    └── stats.h/.c       # Median/IQR/mean/stddev computation & CSV writer
```

---

## Requirements

* **Compiler:** `gcc` (C11/POSIX with `__builtin_clzll` and `clock_gettime(CLOCK_MONOTONIC)`)
* **Build tool:** `make`

---

## Building & Running

```console
# Build the main binary
make

# Run the main executable
make run

# Build and run unit tests
make test

# Build and run the benchmark suite (default settings)
make bench

# Clean build artifacts
make clean
```

The `Makefile` compiles with `-Wall -Wextra -Wpedantic -O3 -Iinclude` (and links `-lm` for the benchmark runner).

---

## Running Benchmarks

You can run benchmarks through `make bench` using optional variables, or invoke `./build/bench_runner` directly.

### Via `make`

```console
# Quick smoke test (16 MB working set, 5 seeds) with CSV export
mkdir -p results
make bench BASE=top_down SEEDS=5 WS=16 CSV=results/smoke.csv

# Full 128 MB working-set run comparing against powersort
make bench BASE=powersort SEEDS=10 WS=128 CSV=results/powersort_128mb.csv
```

### Direct CLI Usage

```console
./build/bench_runner [--base <algo>] [--seeds <N>] [--ws <MB>] [--csv <path>]
```

* `-b, --base <algo>` — Baseline algorithm for speedup calculations (default: `top_down`).
* `-s, --seeds <N>` — Number of independent PRNG seeds per `(dataset, size)` case (default: `5`).
* `-w, --ws <MB>` — Target working-set memory budget in megabytes (default: `128`).
* `-o, --csv <path>` — Export full per-case statistics to a CSV file.
* `-h, --help` — Print usage and available algorithm names.

Positional arguments (`./build/bench_runner [base_algo] [num_seeds] [working_set_mb]`) are also supported.

---

## Benchmarking Methodology

To avoid common microbenchmarking pitfalls, `bench_runner` enforces the following design:

* **Byte-Budgeted Working Set (128 MB default):** For each array size $n$, the harness computes $\text{batch} = \lceil \text{WS\_bytes} / (n \cdot \text{sizeof(int)}) \rceil$ and allocates a single contiguous batch buffer. Copying the full batch before each timed loop evicts earlier elements from L1/L2/L3 caches and amortizes timer overhead on small $n$.
* **Deterministic Paired Seeding (`xoshiro256**`):** Replaces libc `rand()` with a `splitmix64`-seeded `xoshiro256**` generator. Every algorithm sorts the exact same generated batch for a given `(dataset, n, seed)`.
* **Interleaved & Order-Rotated Execution:** Algorithms run back-to-back on the same seed (`seed -> algorithm`), and the starting algorithm rotates across seeds to neutralize CPU thermal throttling and turbo-boost drift.
* **High-Resolution Timing:** Uses `clock_gettime(CLOCK_MONOTONIC)` in double-precision milliseconds, dividing total batch time by `batch_count` in floating point.
* **Automatic Correctness Verification:** Every sorted array in every timed batch is verified with `is_sorted()` immediately after timing stops.

### Built-in Datasets

* **Stochastic (fresh random arrays per batch slot & seed):** `Random`, `Nearly Sorted` (~2% random swaps), `Few Unique` (10 distinct values), `Sorted + Tail` (95% sorted + 5% random tail), `k-Sorted` (block-shuffled with $k = 32$).
* **Deterministic (generated once per size and replicated across the batch):** `Sorted`, `Reversed`, `All Equal`, `Sawtooth` (20 ascending runs), `Organ Pipe`, `Rotated` (shifted by $n/3$), `Interleaved` (worst-case merge comparisons).

---

## Output & Statistics

The terminal prints **median $\pm$ IQR (ms)** and median-based speedups for quick, outlier-resistant inspection. When `--csv` is provided, every row flushes immediately with the following schema:

```text
dataset,n,batch,seeds,working_set_mb,algorithm,base_algorithm,mean_ms,median_ms,stddev_ms,iqr_ms,q1_ms,q3_ms,min_ms,max_ms,speedup_median
```

* **`median_ms` / `iqr_ms` (`q3_ms - q1_ms`):** Primary robust metrics resistant to OS scheduling spikes.
* **`mean_ms` / `stddev_ms`:** Classical summary statistics; comparing `mean_ms` against `median_ms` helps detect skewed or noisy runs.
* **`min_ms` / `max_ms`:** Hardware floor and tail latency bounds.

---

## Adding a New Variant

1. Implement your sorting function in `src/algorithms/` matching `void my_sort(int *arr, size_t n)`.
2. Declare it in `include/mergesort.h`.
3. Register `{"my_sort", my_sort}` in the `algos[]` array in `benchmarks/bench_runner.c`.
4. Rebuild with `make bench`.