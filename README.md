# MergeImplementations

For practical tests with mergesort implementations.

## Mergesort Variants & Benchmarking Harness

Practical C implementations and a benchmarking harness for comparing classical and adaptive mergesort variants—including Top-Down Mergesort, Wild's adaptive check, Powersort, and Trie/LCA-based Powersort variants—with a split-metric operation-counting build, compile-time multi-payload specialization (`int32`, `pair64`, `record64`), live stability verification, and structural/calibration parameter sweeps.

---

## Implemented Algorithms

All variants expose both a self-allocating public entry point (`void (*sort_fn)(Elem *arr, size_t n)`) and a caller-buffered entry point (`void (*sort_buf_fn)(Elem *arr, size_t n, Elem *buf)` requiring $\lfloor n/2 \rfloor$ scratch elements). Every variant uses a shared half-size auxiliary buffer (`merge_buffered`) that copies the smaller of the two runs before merging; the Powersort variants additionally use an inline `merge_buffered_checked` fast-exit when adjacent runs are already ordered. The `*_minrun` variants also expose runtime-parameterized `*_minrun_k[_buf]` entry points for `MIN_RUN` calibration sweeps.

| CLI Name | Functions | Description |
| :--- | :--- | :--- |
| `top_down` | `mergesort_top_down[_buf]` | Classic recursive top-down mergesort. |
| `wild` | `mergesort_wild[_buf]` | Top-down mergesort that skips merging when `arr[mid] <= arr[mid + 1]`. |
| `powersort` | `mergesort_powersort[_buf]` | Adaptive natural mergesort (Munro & Wild) using optimal merge-tree node powers. |
| `powersort_minrun` | `mergesort_powersort_minrun[_buf,_k,_k_buf]` | Powersort extending short natural runs to `MIN_RUN = 24` via insertion sort. |
| `powersort_trie` | `mergesort_powersort_trie[_buf]` | Powersort variant computing merge priorities via 64-bit precomputed-reciprocal trie node indices and `__builtin_clzll` LCA. |
| `powersort_trie_minrun` | `mergesort_powersort_trie_minrun[_buf,_k,_k_buf]` | Trie-based Powersort (precomputed reciprocal) with `MIN_RUN = 24` insertion-sort run extension. |
| `powersort_trie_128bit` | `mergesort_powersort_trie_128bit[_buf]` | Trie-based Powersort using a 128-bit normalized reciprocal multiply-shift for `node_index`. |

---

## Project Structure

```text
.
├── Makefile                      # Isolated build dirs per mode & ELEM_TYPE
├── README.md
├── include/
│   ├── element.h                 # Compile-time Elem specialization (int32 4B, pair64 16B, record64 64B)
│   ├── mergesort.h               # Public, *_buf, and *_minrun_k[_buf] declarations
│   ├── op_counts.h               # Zero-overhead -DCOUNT_OPS instrumentation macros
│   └── utils.h                   # print_array(), is_sorted(), is_sorted_stable()
├── src/
│   ├── main.c                    # Minimal demo binary
│   ├── utils.c
│   └── algorithms/
│       ├── merge.h/.c      # merge_buffered() + adaptive merge_buffered_checked()
│       ├── powersort_common.h    # Shared helpers (reverse_range, next_run, insertion_sort_range, extend_run_k, node_power, trie_msb)
│       ├── top_down.c
│       ├── wild.c
│       ├── powersort.c
│       ├── powersort_minrun.c
│       ├── powersort_trie.c
│       ├── powersort_trie_minrun.c
│       └── powersort_trie_128bit.c
├── tests/
│   └── test_sort.c          # Unit & live stability tests (array + scratch canaries, stable qsort ref, minrun_k, fuzz)
├── benchmarks/
│   ├── bench_runner.c       # CLI, algorithm/size selection, RAM guard, standard timing & op-counting runner
│   ├── harness.h/.c         # Integer-ns timing loop, 64B aligned slabs, prealloc scratch, checksums, op-counting harness
│   ├── datasets.h/.c        # xoshiro256** PRNG & 12 standard input distributions
│   ├── sweeps.h/.c          # 6 structural & MIN_RUN calibration sweeps (timing + op-counting)
│   └── stats.h/.c           # Median/IQR/paired-speedup stats, op-count medians & summary/raw CSV writers
└── scripts/
    └── plot_results.py      # Median + Q1/Q3 shaded band & speedup chart generator
```

---

## Requirements

* **Compiler:** `gcc` (C11/POSIX with `__builtin_clzll`, `aligned_alloc`, and `clock_gettime(CLOCK_MONOTONIC)`)
* **Build tool:** `make`
* **Plotting (optional):** `python3` with `pandas` and `matplotlib`

## Building & Running

All builds compile cleanly under `-Wall -Wextra -Wpedantic` with automatic header dependency tracking (`-MMD -MP`) and isolated build directories:

* **Sanitizer tests (`build-san*/`):** `make test-san` (`-g -O1 -fsanitize=address,undefined`)
* **Portable release (`build*/`):** `make test`, `make bench`, `make sweep` (`-O3 -DNDEBUG`)
* **Native CPU release (`build-native*/`):** `make test NATIVE=1`, `make bench NATIVE=1`, `make sweep NATIVE=1` (`-O3 -DNDEBUG -march=native`, enabling hardware `lzcnt` for `__builtin_clzll`)
* **Operation counting (`build-count*/`):** `make count`, `make count-sweep` (`-O3 -DNDEBUG -DCOUNT_OPS`, zero overhead in timing builds)

### Multi-Type Payload Support (`ELEM_TYPE`)

Select the compiled element type via `ELEM_TYPE=int32|pair64|record64` (default: `int32`):

| `ELEM_TYPE` | Size | Layout | Stability Verification |
| :--- | :--- | :--- | :--- |
| `int32` | 4 B | `int32_t` | n/a |
| `pair64` | 16 B | `{ int64_t key; uint64_t orig_idx; }` | Live (`is_sorted_stable()` + tie-breaking `qsort`) |
| `record64` | 64 B | `{ int64_t key; uint64_t orig_idx; uint64_t payload[6]; }` | Live + full-payload hash & byte-exact `memcmp` |

---

## Usage Examples

### Run Unit & Stability Tests

```bash
make test-san && make test && make test NATIVE=1

# Full verification across all 3 payload types
for t in int32 pair64 record64; do
    make test-san ELEM_TYPE=$t && make test ELEM_TYPE=$t && make test NATIVE=1 ELEM_TYPE=$t
done
```

### Wall-Clock Benchmarks (`make bench`)

Default standard suite covers **12 distributions** (`Random`, `Sorted`, `Nearly Sorted`, `Reversed`, `Few Unique`, `All Equal`, `Sorted + Tail`, `Sawtooth`, `Organ Pipe`, `Rotated`, `k-Sorted`, `Interleaved`) across **12 sizes** (`64, 256, 1024, 4096, 10000, 100000, 500000, 1000000, 2000000, 8000000, 16000000, 32000000`), guarded by a `--max-mem` RAM budget (default `2048` MB).

```bash
# Default portable benchmark
make bench

# Quick smoke test on small sizes (3 seeds)
make bench NATIVE=1 SEEDS=3 SIZES=64,256,1024,4096 ARGS="--algos top_down,powersort,powersort_minrun"

# Targeted run with summary + raw CSV export
make bench NATIVE=1 SEEDS=5 WS=16 SIZES=10000,100000,1000000 \
    ARGS="--algos top_down,powersort_trie,powersort_trie_128bit --base top_down \
    --csv results/bench_summary.csv --raw-csv results/bench_raw.csv"

# Full 128 MB working-set run across all variants
make bench NATIVE=1 BASE=powersort SEEDS=10 WS=128 CSV=results/powersort_128mb.csv

# 64-byte cache-line record benchmark with RAM cap
make bench NATIVE=1 ELEM_TYPE=record64 SEEDS=5 MAX_MEM=2048 SIZES=4096,100000,1000000,8000000 \
    ARGS="--algos top_down,powersort,powersort_minrun --csv results/record64.csv"

# Compare end-to-end API cost (including per-call malloc/free)
make bench NATIVE=1 BASE=top_down SEEDS=5 WS=16 ARGS="--alloc-mode internal --csv results/internal_alloc.csv"
```

### Parameter Sweeps (`make sweep`)

Holds array size $n$ fixed (default `1,000,000`) and sweeps one parameter across a curve:

* **`swap_pct`** (`0%`–`50%`): Random swaps on a sorted array.
* **`k_sorted`** ($k \in [1, 16384]$): Block-shuffled arrays of block size $k$.
* **`skewed_runs`** ($R \in [2, 65536]$): $R$ strictly ascending runs with exponential (unequal) lengths.
* **`unique_vals`** ($U \in [1, 262144]$): Uniform random keys in $[0, U)$.
* **`sorted_tail`** (`0%`–`100%`): Sorted prefix followed by a random unsorted tail.
* **`minrun`** ($\text{MIN\_RUN} \in \{8, 16, 24, 32, 48, 64\}$): Calibrates the insertion-sort run-extension cutoff for `powersort_minrun` and `powersort_trie_minrun` on uniform random input.

```bash
# List all available sweeps
./build/bench_runner --list-sweeps

# Targeted two-variant sweep with raw per-seed CSV
make sweep NATIVE=1 SWEEP=swap_pct N=100000 SEEDS=5 WS=16 ARGS="--algos powersort_trie,powersort_trie_minrun --base powersort_trie --csv results/swap_summary.csv --raw-csv results/swap_raw.csv"

# MIN_RUN cutoff calibration on int32 vs record64 across {8, 16, 24, 32, 48, 64}
make sweep NATIVE=1 ELEM_TYPE=int32 SWEEP=minrun N=500000 SEEDS=3 \
    ARGS="--algos powersort,powersort_minrun,powersort_trie_minrun --csv results/minrun_int32.csv"

make sweep NATIVE=1 ELEM_TYPE=record64 SWEEP=minrun N=500000 SEEDS=3 \
    ARGS="--algos powersort,powersort_minrun,powersort_trie_minrun --csv results/minrun_record64.csv"

# Full 1M-element sweep across all curves
make sweep NATIVE=1 SWEEP=all N=1000000 BASE=powersort SEEDS=10 WS=128 CSV=results/sweeps_1m.csv
```

### Exact Operation Counting (`make count` / `make count-sweep`)

Runs the dedicated `-DCOUNT_OPS` binary (`build-count*/count_runner`) on the exact same RNG seeds and inputs as `make bench` (with `batch = 1`), logging hardware-independent median **comparisons**, **element moves**, **total merge cost** $\sum(|A| + |B|)$, **merges**, and **runs** (plus normalized `/n` ratios):

```bash
# Standard suite operation counts
make count SEEDS=3 SIZES=10000,100000,1000000 \
    CSV=results/counts.csv \
    ARGS="--algos top_down,wild,powersort,powersort_minrun,powersort_trie,powersort_trie_128bit"

# Sweep operation counts (e.g., MIN_RUN trade-off between merge cost and insertion-sort moves)
make count-sweep SWEEP=minrun N=100000 SEEDS=3 \
    CSV=results/count_minrun.csv \
    ARGS="--algos powersort,powersort_minrun,powersort_trie_minrun"
```

### Direct CLI Usage

```bash
./build/bench_runner [--algos <a,b,c>] [--base <algo>] [--sizes <n1,n2,...>] \
                     [--seeds <N>] [--ws <MB>] [--max-mem <MB>] \
                     [--alloc-mode <prealloc|internal>] [--csv <path>] [--raw-csv <path>]

./build/bench_runner --sweep <name|all> [--n <size>] [--algos <a,b,c>] [--base <algo>] \
                     [--seeds <N>] [--ws <MB>] [--alloc-mode <prealloc|internal>] \
                     [--csv <path>] [--raw-csv <path>]

./build/bench_runner --list-sweeps
```

| Make Var | CLI Flag | Default | Description |
| :--- | :--- | :--- | :--- |
| `BASE=...` | `--base <algo>` | first selected | Baseline algorithm for speedup ratios |
| `SIZES=...` | `--sizes <n1,n2,...>` | 12 default sizes | Comma-separated array lengths |
| `SEEDS=...` | `--seeds <N>` | `5` | Number of RNG seeds per case |
| `WS=...` | `--ws <MB>` | `128` | Working-set batch size in MB (timing builds) |
| `MAX_MEM=...` | `--max-mem <MB>` | `2048` | Peak RAM budget per size; larger sizes print `[SKIP]` |
| `CSV=...` | `--csv <path>` | none | Summary CSV output path |
| `SWEEP=...` | `--sweep <name\|all>` | `all` | Sweep to run |
| `N=...` | `--n <size>` | `1000000` | Array length for sweeps |
| `ARGS="..."` | `--algos`, `--alloc-mode`, `--raw-csv` | — | Extra CLI flags (`--alloc-mode prealloc\|internal`) |

---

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

* **Split-Metric Architecture (`make bench` vs. `make count`):** Wall-clock timing binaries are compiled without `-DCOUNT_OPS` so counter macros expand to raw C comparisons and `((void)0)`, ensuring zero instrumentation overhead during timing runs.
* **Separated Scratch Allocation (`--alloc-mode prealloc` default):** Pre-allocates and pre-touches (`memset`) a single reusable $\lfloor n/2 \rfloor$ scratch buffer outside the timed loop, eliminating `malloc`/`mmap` page-fault noise and allocator asymmetry on sorted/equal inputs. Pass `--alloc-mode internal` to measure end-to-end API cost.
* **64-Byte Cache-Line Aligned Slabs:** `base_batch`, `work_batch`, and `scratch` are allocated via `aligned_alloc(64, ...)` to eliminate heap-offset alignment jitter.
* **Byte-Budgeted Working Set (128 MB default):** Computes $\text{batch} = \lceil \text{WS\_bytes} / (n \cdot \text{sizeof(Elem)}) \rceil$ and allocates contiguous batch buffers so small-$n$ tests evict L1/L2/L3 caches and amortize timer overhead. Set `--ws` to at least $3\times$–$4\times$ your CPU's L3 cache size for cold-cache measurements.
* **Deterministic Paired Seeding (`xoshiro256**`):** Seeded via `splitmix64`; every algorithm sorts the exact same generated batch for each `(case, n, seed)`.
* **Interleaved & Order-Rotated Execution:** Algorithms run back-to-back on the same seed (`seed -> algorithm`), rotating the starting algorithm across seeds to neutralize thermal throttling and turbo-boost drift.
* **Integer-Nanosecond Timing:** Uses `clock_gettime(CLOCK_MONOTONIC)` and subtracts `struct timespec` fields in 64-bit integer nanoseconds before converting to double-precision milliseconds.
* **Automatic Correctness, Stability & Integrity Verification:** Every timed and counted batch is checked out-of-band with both `is_sorted_stable()` and an order-independent 128-bit multiset hash (`sum` + `xor` of `splitmix64`-mixed full elements, including `orig_idx` and `payload[6]`) immediately after timing stops.

## Output & Statistics

The timing terminal prints **median** $\pm$ **IQR (ms)** (automatically switching to higher precision below `1.0 ms` for small-$n$ runs) and **paired per-seed median speedups** ($\operatorname{median}_s(\text{base}_s / \text{algo}_s)$). CSV exports flush every row immediately:

* **Standard Summary CSV (`--csv`):** `dataset,n,batch,seeds,working_set_mb,algorithm,base_algorithm,mean_ms,median_ms,stddev_ms,iqr_ms,q1_ms,q3_ms,min_ms,max_ms,speedup_median,paired_speedup_median,paired_speedup_iqr`
* **Sweep Summary CSV (`--csv`):** `sweep,param_name,param_value,n,batch,seeds,working_set_mb,algorithm,base_algorithm,mean_ms,median_ms,stddev_ms,iqr_ms,q1_ms,q3_ms,min_ms,max_ms,speedup_median,paired_speedup_median,paired_speedup_iqr`
* **Standard Raw CSV (`--raw-csv`):** `dataset,n,batch,working_set_mb,alloc_mode,algorithm,seed_idx,time_ms`
* **Sweep Raw CSV (`--raw-csv`):** `sweep,param_name,param_value,n,batch,working_set_mb,alloc_mode,algorithm,seed_idx,time_ms`
* **Op-Count Summary CSV (`make count --csv`):** `dataset,n,seeds,algorithm,comparisons,moves,merge_cost,merges,runs,cmp_per_n,moves_per_n,merge_cost_per_n`
* **Op-Count Sweep CSV (`make count-sweep --csv`):** `sweep,param_name,param_value,n,seeds,algorithm,comparisons,moves,merge_cost,merges,runs,cmp_per_n,moves_per_n,merge_cost_per_n`
* **Op-Count Raw CSVs (`--raw-csv`):** Per-seed `comparisons,moves,merge_cost,merges,runs` for both standard and sweep runs.

## Adding a New Variant

1. Implement both `void my_sort(Elem *arr, size_t n)` and `void my_sort_buf(Elem *arr, size_t n, Elem *buf)` in `src/algorithms/`, using `OP_CMP_LE` / `OP_CMP_GT` and `OP_ADD_MOVES` (from `op_counts.h`) for element comparisons and moves.
2. Declare both in `include/mergesort.h`.
3. Register `{"my_sort", my_sort, my_sort_buf}` in `ALGOS[]` in `tests/test_sort.c` and `all_algos[]` in `benchmarks/bench_runner.c`.
4. Verify across all payload types with `make test-san && make test && make test NATIVE=1`, then run `make bench`, `make sweep`, or `make count`.