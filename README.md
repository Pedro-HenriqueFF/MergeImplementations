# MergeImplementations

For practical tests with mergesort implementations.

## Mergesort Variants & Benchmarking Harness

Practical C implementations and a benchmarking harness for comparing classical and adaptive mergesort variants—including Top-Down Mergesort, Wild's adaptive check, Powersort, and Trie/LCA-based Powersort variants.

## Implemented Algorithms

All variants expose both a self-allocating public entry point (`void (*sort_fn)(int *arr, size_t n)`) and a caller-buffered entry point (`void (*sort_buf_fn)(int *arr, size_t n, int *buf)` requiring $\lfloor n/2 \rfloor$ scratch elements). Every variant uses a shared half-size auxiliary buffer (`merge_buffered`) that copies the smaller of the two runs before merging; the Powersort variants additionally use an inline `merge_buffered_checked` fast-exit when adjacent runs are already ordered.

| CLI Name | Functions | Description |
| :--- | :--- | :--- |
| `top_down` | `mergesort_top_down[_buf]` | Classic recursive top-down mergesort. |
| `wild` | `mergesort_wild[_buf]` | Top-down mergesort that skips merging when `arr[mid] <= arr[mid + 1]`. |
| `powersort` | `mergesort_powersort[_buf]` | Adaptive natural mergesort (Munro & Wild) using optimal merge-tree node powers. |
| `powersort_minrun` | `mergesort_powersort_minrun[_buf]` | Powersort extending short natural runs to `MIN_RUN = 24` via insertion sort. |
| `powersort_trie` | `mergesort_powersort_trie[_buf]` | Powersort variant computing merge priorities via 64-bit precomputed-reciprocal trie node indices and `__builtin_clzll` LCA. |
| `powersort_trie_minrun` | `mergesort_powersort_trie_minrun[_buf]` | Trie-based Powersort (precomputed reciprocal) with `MIN_RUN = 24` insertion-sort run extension. |
| `powersort_trie_128bit` | `mergesort_powersort_trie_128bit[_buf]` | Trie-based Powersort using a 128-bit normalized reciprocal multiply-shift for `node_index`. |

## Project Structure

```text
.
├── Makefile
├── include/
│   ├── mergesort.h
│   └── utils.h
├── src/
│   ├── main.c
│   ├── utils.c
│   └── algorithms/
│       ├── merge.h
│       ├── merge.c
│       ├── powersort_common.h
│       ├── powersort.c
│       ├── powersort_minrun.c
│       ├── powersort_trie.c
│       ├── powersort_trie_128bit.c
│       ├── powersort_trie_minrun.c
│       ├── top_down.c
│       └── wild.c
├── tests/
│   └── test_sort.c          # Unit tests (array + scratch canaries, qsort ref, exhaustive small, fuzz)
├── benchmarks/
│   ├── bench_runner.c       # CLI, algorithm selection, standard suite runner, table output
│   ├── harness.h/.c         # Integer-ns timing loop, 64B aligned slabs, prealloc scratch, checksums
│   ├── datasets.h/.c        # xoshiro256** PRNG & 12 standard input distributions
│   ├── sweeps.h/.c          # Structural parameter sweeps (swap %, k, skewed runs, etc.)
│   └── stats.h/.c           # Median/IQR/paired-speedup stats & summary/raw CSV writers
└── scripts/
    └── plot_results.py      # Median + Q1/Q3 shaded band & speedup chart generator
```

## Requirements

* **Compiler:** `gcc` (C11/POSIX with `__builtin_clzll`, `aligned_alloc`, and `clock_gettime(CLOCK_MONOTONIC)`)
* **Build tool:** `make`
* **Plotting (optional):** `python3` with `pandas` and `matplotlib`

## Building & Running

The `Makefile` uses automatic header dependency tracking (`-MMD -MP`) and isolates build artifacts across three directories so you can switch modes without `make clean`:

* **`build/` (`NATIVE=0`, default):** Portable `-O3 -DNDEBUG` release build.
* **`build-native/` (`NATIVE=1`):** Host-tuned `-O3 -DNDEBUG -march=native` build (enables hardware `lzcnt` for `__builtin_clzll` in `powersort_trie*`).
* **`build-san/` (`make test-san`):** Debug `-g -O1 -fsanitize=address,undefined` build with assertions enabled.

```console
# Build and run the main demo binary
make
make run

# Run unit tests (release -O3)
make test

# Run unit tests with AddressSanitizer + UndefinedBehaviorSanitizer
make test-san

# Run unit tests or benchmarks with -march=native
make test NATIVE=1
make bench NATIVE=1

# Clean all build directories
make clean
```

## Running Benchmarks

All variants are registered by default. Use `--algos` to benchmark a subset, `--alloc-mode` to switch between pre-allocated scratch (default) and internal `malloc`/`free`, and `--csv` / `--raw-csv` to export summary and per-seed data. Always ensure the output directory exists first (`mkdir -p results`).

### 1. Standard Suite (`make bench`)

Benchmarks selected variants across 12 distributions and 5 array sizes (`10k` to `2M`).

```console
mkdir -p results

# Quick smoke test (16 MB working set, 5 seeds) with summary + raw CSV export
make bench NATIVE=1 SEEDS=5 WS=16 ARGS="--algos top_down,powersort_trie,powersort_trie_128bit --base top_down --csv results/bench_summary.csv --raw-csv results/bench_raw.csv"

# Full 128 MB working-set run across all variants
make bench NATIVE=1 BASE=powersort SEEDS=10 WS=128 CSV=results/powersort_128mb.csv

# Compare end-to-end API cost (including per-call malloc/free)
make bench NATIVE=1 BASE=top_down SEEDS=5 WS=16 ARGS="--alloc-mode internal --csv results/internal_alloc.csv"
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

# Targeted two-variant sweep with raw per-seed CSV
make sweep NATIVE=1 SWEEP=swap_pct N=100000 SEEDS=5 WS=16 ARGS="--algos powersort_trie,powersort_trie_minrun --base powersort_trie --csv results/swap_summary.csv --raw-csv results/swap_raw.csv"

# Full 1M-element sweep across all 5 curves
make sweep NATIVE=1 SWEEP=all N=1000000 BASE=powersort SEEDS=10 WS=128 CSV=results/sweeps_1m.csv
```

### Direct CLI Usage

```console
./build/bench_runner [--algos <a,b,c>] [--base <algo>] [--seeds <N>] [--ws <MB>] \
                     [--alloc-mode <prealloc|internal>] [--csv <path>] [--raw-csv <path>]

./build/bench_runner --sweep <name|all> [--n <size>] [--algos <a,b,c>] [--base <algo>] \
                     [--seeds <N>] [--ws <MB>] [--alloc-mode <prealloc|internal>] \
                     [--csv <path>] [--raw-csv <path>]

./build/bench_runner --list-sweeps
```

* `--algos <a,b,c>`: Comma-separated subset of registered algorithms (flag order relative to `--base` does not matter; `--base` must be in the selected subset).
* `--alloc-mode <prealloc|internal>`: `prealloc` (default) times `*_buf()` with a single pre-touched scratch buffer; `internal` times the self-allocating public wrappers.
* `--csv <path>`: Writes aggregated per-case statistics.
* `--raw-csv <path>`: Writes one row per `(case, algorithm, seed_idx)` for paired statistical testing.
* Extra flags can be forwarded through Make via `ARGS="..."`.

## Plotting Results

`scripts/plot_results.py` auto-detects whether a summary CSV came from `make bench` or `make sweep` and generates PNG charts with median lines, Q1–Q3 shaded interquartile bands, and speedup curves:

```console
# Plot standard benchmark CSV -> plots/standard/standard_runtime.png & standard_speedup.png
python3 scripts/plot_results.py results/powersort_128mb.csv --out-dir plots/standard

# Plot parameter-sweep CSV -> plots/sweeps/sweep_<name>.png
python3 scripts/plot_results.py results/sweeps_1m.csv --out-dir plots/sweeps
```

Pass `--log-y` to use a logarithmic y-axis on runtime plots.

## Benchmarking Methodology

* **Separated Scratch Allocation (`--alloc-mode prealloc` default):** Pre-allocates and pre-touches (`memset`) a single reusable $\lfloor n/2 \rfloor$ scratch buffer outside the timed loop, eliminating `malloc`/`mmap` page-fault noise and allocator asymmetry on sorted/equal inputs. Pass `--alloc-mode internal` to measure end-to-end API cost.
* **64-Byte Cache-Line Aligned Slabs:** `base_batch`, `work_batch`, and `scratch` are allocated via `aligned_alloc(64, ...)` to eliminate heap-offset alignment jitter.
* **Byte-Budgeted Working Set (128 MB default):** Computes $\text{batch} = \lceil \text{WS\_bytes} / (n \cdot \text{sizeof(int)}) \rceil$ and allocates contiguous batch buffers so small-$n$ tests evict L1/L2/L3 caches and amortize timer overhead. Set `--ws` to at least $3\times$–$4\times$ your CPU's L3 cache size for cold-cache measurements.
* **Deterministic Paired Seeding (`xoshiro256**`):** Seeded via `splitmix64`; every algorithm sorts the exact same generated batch for each `(case, n, seed)`.
* **Interleaved & Order-Rotated Execution:** Algorithms run back-to-back on the same seed (`seed -> algorithm`), rotating the starting algorithm across seeds to neutralize thermal throttling and turbo-boost drift.
* **Integer-Nanosecond Timing:** Uses `clock_gettime(CLOCK_MONOTONIC)` and subtracts `struct timespec` fields in 64-bit integer nanoseconds before converting to double-precision milliseconds.
* **Automatic Correctness & Integrity Verification:** Every timed batch is checked out-of-band with both `is_sorted()` and an order-independent 128-bit multiset hash (`sum` + `xor` of `splitmix64`-mixed elements) immediately after timing stops.

## Output & Statistics

The terminal prints **median** $\pm$ **IQR (ms)** and **paired per-seed median speedups** ($\operatorname{median}_s(\text{base}_s / \text{algo}_s)$). CSV exports flush every row immediately:

* **Standard Summary CSV (`--csv`):** `dataset,n,batch,seeds,working_set_mb,algorithm,base_algorithm,mean_ms,median_ms,stddev_ms,iqr_ms,q1_ms,q3_ms,min_ms,max_ms,speedup_median,paired_speedup_median,paired_speedup_iqr`
* **Sweep Summary CSV (`--csv`):** `sweep,param_name,param_value,n,batch,seeds,working_set_mb,algorithm,base_algorithm,mean_ms,median_ms,stddev_ms,iqr_ms,q1_ms,q3_ms,min_ms,max_ms,speedup_median,paired_speedup_median,paired_speedup_iqr`
* **Standard Raw CSV (`--raw-csv`):** `dataset,n,batch,working_set_mb,alloc_mode,algorithm,seed_idx,time_ms`
* **Sweep Raw CSV (`--raw-csv`):** `sweep,param_name,param_value,n,batch,working_set_mb,alloc_mode,algorithm,seed_idx,time_ms`

## Adding a New Variant

1. Implement both `void my_sort(int *arr, size_t n)` and `void my_sort_buf(int *arr, size_t n, int *buf)` in `src/algorithms/`.
2. Declare both in `include/mergesort.h`.
3. Register `{"my_sort", my_sort, my_sort_buf}` in `ALGOS[]` in `tests/test_sort.c` and `all_algos[]` in `benchmarks/bench_runner.c`.
4. Verify with `make test-san && make test && make test NATIVE=1`, then run `make bench` or `make sweep`.