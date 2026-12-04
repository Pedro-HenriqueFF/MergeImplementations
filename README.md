# MergeImplementations

For practical tests with mergesort implementations.

## Mergesort Variants & Benchmarking Harness

A C implementation and rigorous benchmarking suite for comparing classical and adaptive mergesort variants—including Top-Down Mergesort, Wild's adaptive check, Powersort, and a Trie/LCA-based Powersort variant.

## Implemented Algorithms

All variants share a common `void (*sort_fn)(int *arr, size_t n)` signature and use a shared half-size auxiliary buffer (`merge_buffered`) that copies the smaller of the two runs before merging.

| CLI Name | Function | Description |
| :--- | :--- | :--- |
| `top_down` | `mergesort_top_down` | Classic recursive top-down mergesort. |
| `wild` | `mergesort_wild` | Top-down mergesort that skips merging when `arr[mid] <= arr[mid + 1]`. |
| `powersort` | `mergesort_powersort` | Adaptive natural mergesort (Munro & Wild) using optimal merge-tree node powers. |
| `powersort_trie` | `mergesort_powersort_trie` | Powersort variant computing merge priorities via trie node indices and `__builtin_clzll` LCA. |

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
├── benchmarks/
│   ├── bench_runner.c   # CLI, standard suite runner, table output
│   ├── harness.h/.c     # Shared timing loop, batching, interleaved execution
│   ├── datasets.h/.c    # xoshiro256** PRNG & 12 standard input distributions
│   ├── sweeps.h/.c      # Structural parameter sweeps (swap %, k, skewed runs, etc.)
│   └── stats.h/.c       # Median/IQR/mean/stddev computation & CSV writers
└── scripts/
    └── plot_results.py  # Median + Q1/Q3 shaded band & speedup chart generator
```

## Requirements

* **Compiler:** `gcc` (C11/POSIX with `__builtin_clzll` and `clock_gettime(CLOCK_MONOTONIC)`)
* **Build tool:** `make`
* **Plotting (optional):** `python3` with `pandas` and `matplotlib`

## Building & Running

```console
# Build the main binary
make

# Run the main executable
make run

# Build and run unit tests
make test

# Build and run the standard benchmark suite
make bench

# Build and run structural parameter sweeps
make sweep

# Clean build artifacts
make clean
```

The `Makefile` compiles with `-Wall -Wextra -Wpedantic -O3 -Iinclude` and links `-lm` for the benchmark runner.

## Running Benchmarks

### 1. Standard Suite (`make bench`)

Benchmarks all variants across 12 distributions and 5 array sizes (`10k` to `2M`).

```console
# Quick smoke test (16 MB working set, 5 seeds) with CSV export
mkdir -p results
make bench BASE=top_down SEEDS=5 WS=16 CSV=results/smoke.csv

# Full 128 MB working-set run comparing against powersort
make bench BASE=powersort SEEDS=10 WS=128 CSV=results/powersort_128mb.csv
```

### 2. Structural Parameter Sweeps (`make sweep`)

Holds array size $n$ fixed (default `1,000,000`) and sweeps one structural disorder parameter across a curve:

* **`swap_pct`** (`0%`–`50%`): Random swaps on a sorted array.
* **`k_sorted`** ($k \in [1, 16384]$): Block-shuffled arrays of block size $k$.
* **`skewed_runs`** ($R \in [2, 65536]$): $R$ strictly ascending runs with exponential (unequal) lengths.
* **`unique_vals`** ($U \in [1, 262144]$): Uniform random keys in $[0, U)$.
* **`sorted_tail`** (`0%`–`100%`): Sorted prefix followed by a random unsorted tail.

```console
# List all available sweeps
./build/bench_runner --list-sweeps

# Single sweep smoke test
make sweep SWEEP=skewed_runs N=100000 BASE=powersort SEEDS=5 WS=16 CSV=results/skewed_smoke.csv

# Full 1M-element sweep across all 5 curves
make sweep SWEEP=all N=1000000 BASE=powersort SEEDS=10 WS=128 CSV=results/sweeps_1m.csv
```

### Direct CLI Usage

```console
./build/bench_runner [--base <algo>] [--seeds <N>] [--ws <MB>] [--csv <path>]
./build/bench_runner --sweep <name|all> [--n <size>] [--base <algo>] [--seeds <N>] [--ws <MB>] [--csv <path>]
```

## Plotting Results

`scripts/plot_results.py` auto-detects whether a CSV came from `make bench` or `make sweep` and generates PNG charts with median lines, Q1–Q3 shaded interquartile bands, and speedup curves:

```console
# Plot standard benchmark CSV -> plots/standard_runtime.png & plots/standard_speedup.png
python3 scripts/plot_results.py results/powersort_128mb.csv --out-dir plots/standard

# Plot parameter-sweep CSV -> plots/sweeps/sweep_<name>.png
python3 scripts/plot_results.py results/sweeps_1m.csv --out-dir plots/sweeps
```

Pass `--log-y` to use a logarithmic y-axis on runtime plots.

## Benchmarking Methodology

* **Byte-Budgeted Working Set (128 MB default):** Computes $\text{batch} = \lceil \text{WS\_bytes} / (n \cdot \text{sizeof(int)}) \rceil$ and allocates a single contiguous batch buffer so small-$n$ tests evict L1/L2/L3 caches and amortize timer overhead.
* **Deterministic Paired Seeding (`xoshiro256**`):** Seeded via `splitmix64`; every algorithm sorts the exact same generated batch for each `(case, n, seed)`.
* **Interleaved & Order-Rotated Execution:** Algorithms run back-to-back on the same seed (`seed -> algorithm`), rotating the starting algorithm across seeds to neutralize thermal throttling and turbo-boost drift.
* **High-Resolution Timing:** Uses `clock_gettime(CLOCK_MONOTONIC)` in double-precision milliseconds.
* **Automatic Correctness Verification:** Every sorted array in every timed batch is verified with `is_sorted()` immediately after timing stops.

## Output & Statistics

The terminal prints **median** $\pm$ **IQR (ms)** and median-based speedups. CSV exports flush every row immediately and include:

* **Standard CSV:** `dataset,n,batch,seeds,working_set_mb,algorithm,base_algorithm,mean_ms,median_ms,stddev_ms,iqr_ms,q1_ms,q3_ms,min_ms,max_ms,speedup_median`
* **Sweep CSV:** `sweep,param_name,param_value,n,batch,seeds,working_set_mb,algorithm,base_algorithm,mean_ms,median_ms,stddev_ms,iqr_ms,q1_ms,q3_ms,min_ms,max_ms,speedup_median`

## Adding a New Variant

1. Implement your sorting function in `src/algorithms/` matching `void my_sort(int *arr, size_t n)`.
2. Declare it in `include/mergesort.h`.
3. Register `{"my_sort", my_sort}` in `algos[]` in `benchmarks/bench_runner.c`.
4. Rebuild with `make bench` or `make sweep`.
