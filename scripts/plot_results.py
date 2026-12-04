#!/usr/bin/env python3
"""Plot standard benchmark CSVs and structural parameter-sweep CSVs.

Auto-detects CSV type from its header and outputs PNG charts with median curves,
Q1-Q3 shaded interquartile bands, and median speedup comparisons.
"""

import argparse
import math
from pathlib import Path

import matplotlib.pyplot as plt
import pandas as pd


def should_use_log_x(values) -> bool:
    """Use log/symlog x-axis when positive values span at least two orders of magnitude."""
    positives = [v for v in values if v > 0]
    if len(positives) < 2:
        return False
    return (max(positives) / min(positives)) >= 100.0


def apply_x_scale(ax, values) -> None:
    if not should_use_log_x(values):
        return
    if any(v <= 0 for v in values):
        positives = [v for v in values if v > 0]
        ax.set_xscale("symlog", linthresh=min(positives))
    else:
        ax.set_xscale("log")


def plot_standard_csv(df: pd.DataFrame, out_dir: Path, dpi: int, log_y: bool) -> None:
    datasets = list(df["dataset"].unique())
    algos = list(df["algorithm"].unique())
    base_algo = df["base_algorithm"].iloc[0]

    cols = 3
    rows = math.ceil(len(datasets) / cols)

    # 1. Runtime (median + Q1-Q3 shaded band)
    fig, axes = plt.subplots(rows, cols, figsize=(5.2 * cols, 3.8 * rows), squeeze=False)
    for idx, dataset in enumerate(datasets):
        ax = axes[idx // cols][idx % cols]
        sub = df[df["dataset"] == dataset]

        for algo in algos:
            a_df = sub[sub["algorithm"] == algo].sort_values("n")
            ax.plot(a_df["n"], a_df["median_ms"], marker="o", linewidth=1.8, label=algo)
            ax.fill_between(a_df["n"], a_df["q1_ms"], a_df["q3_ms"], alpha=0.18)

        ax.set_title(dataset)
        ax.set_xlabel("Array size (n)")
        ax.set_ylabel("Time (ms)")
        apply_x_scale(ax, sub["n"].unique())
        if log_y:
            ax.set_yscale("log")
        ax.grid(True, linestyle="--", alpha=0.4)

    for idx in range(len(datasets), rows * cols):
        axes[idx // cols][idx % cols].set_visible(False)

    handles, labels = axes[0][0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", ncol=len(algos), frameon=False)
    fig.suptitle("Mergesort Variants — Median Runtime (Q1–Q3 Band)", y=0.995, fontsize=13)
    fig.tight_layout(rect=[0, 0, 1, 0.95])

    runtime_path = out_dir / "standard_runtime.png"
    fig.savefig(runtime_path, dpi=dpi)
    plt.close(fig)
    print(f"Saved: {runtime_path}")

    # 2. Speedup vs base algorithm
    fig, axes = plt.subplots(rows, cols, figsize=(5.2 * cols, 3.8 * rows), squeeze=False)
    for idx, dataset in enumerate(datasets):
        ax = axes[idx // cols][idx % cols]
        sub = df[df["dataset"] == dataset]

        for algo in algos:
            a_df = sub[sub["algorithm"] == algo].sort_values("n")
            ax.plot(a_df["n"], a_df["speedup_median"], marker="o", linewidth=1.8, label=algo)

        ax.axhline(1.0, color="black", linestyle=":", linewidth=1.0, alpha=0.7)
        ax.set_title(dataset)
        ax.set_xlabel("Array size (n)")
        ax.set_ylabel(f"Speedup vs {base_algo} (x)")
        apply_x_scale(ax, sub["n"].unique())
        ax.grid(True, linestyle="--", alpha=0.4)

    for idx in range(len(datasets), rows * cols):
        axes[idx // cols][idx % cols].set_visible(False)

    handles, labels = axes[0][0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", ncol=len(algos), frameon=False)
    fig.suptitle(f"Mergesort Variants — Median Speedup vs {base_algo}", y=0.995, fontsize=13)
    fig.tight_layout(rect=[0, 0, 1, 0.95])

    speedup_path = out_dir / "standard_speedup.png"
    fig.savefig(speedup_path, dpi=dpi)
    plt.close(fig)
    print(f"Saved: {speedup_path}")


def plot_sweep_csv(df: pd.DataFrame, out_dir: Path, dpi: int, log_y: bool) -> None:
    sweeps = list(df["sweep"].unique())
    algos = list(df["algorithm"].unique())
    base_algo = df["base_algorithm"].iloc[0]

    for sweep in sweeps:
        sub = df[df["sweep"] == sweep]
        param_name = sub["param_name"].iloc[0]
        n_val = int(sub["n"].iloc[0])
        param_vals = sub["param_value"].unique()

        fig, (ax_time, ax_spd) = plt.subplots(1, 2, figsize=(12.5, 4.6))

        for algo in algos:
            a_df = sub[sub["algorithm"] == algo].sort_values("param_value")
            ax_time.plot(
                a_df["param_value"], a_df["median_ms"],
                marker="o", linewidth=1.8, label=algo
            )
            ax_time.fill_between(
                a_df["param_value"], a_df["q1_ms"], a_df["q3_ms"], alpha=0.18
            )
            ax_spd.plot(
                a_df["param_value"], a_df["speedup_median"],
                marker="o", linewidth=1.8, label=algo
            )

        ax_time.set_title("Median Runtime (Q1–Q3 Band)")
        ax_time.set_xlabel(param_name)
        ax_time.set_ylabel("Time (ms)")
        apply_x_scale(ax_time, param_vals)
        if log_y:
            ax_time.set_yscale("log")
        ax_time.grid(True, linestyle="--", alpha=0.4)

        ax_spd.axhline(1.0, color="black", linestyle=":", linewidth=1.0, alpha=0.7)
        ax_spd.set_title(f"Median Speedup vs {base_algo}")
        ax_spd.set_xlabel(param_name)
        ax_spd.set_ylabel(f"Speedup vs {base_algo} (x)")
        apply_x_scale(ax_spd, param_vals)
        ax_spd.grid(True, linestyle="--", alpha=0.4)

        handles, labels = ax_time.get_legend_handles_labels()
        fig.legend(handles, labels, loc="upper center", ncol=len(algos), frameon=False)
        fig.suptitle(f"Sweep: {sweep} (n = {n_val:,})", y=0.99, fontsize=13)
        fig.tight_layout(rect=[0, 0, 1, 0.92])

        out_path = out_dir / f"sweep_{sweep}.png"
        fig.savefig(out_path, dpi=dpi)
        plt.close(fig)
        print(f"Saved: {out_path}")


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Plot Mergesort benchmark or parameter-sweep CSV results."
    )
    parser.add_argument("csv_file", type=Path, help="Path to input CSV file")
    parser.add_argument(
        "-o", "--out-dir", type=Path, default=Path("plots"),
        help="Directory for output PNG files (default: plots/)"
    )
    parser.add_argument("--dpi", type=int, default=160, help="Output image DPI (default: 160)")
    parser.add_argument("--log-y", action="store_true", help="Use logarithmic y-axis for runtime plots")
    args = parser.parse_args()

    df = pd.read_csv(args.csv_file)
    args.out_dir.mkdir(parents=True, exist_ok=True)

    if "sweep" in df.columns:
        plot_sweep_csv(df, args.out_dir, args.dpi, args.log_y)
    elif "dataset" in df.columns:
        plot_standard_csv(df, args.out_dir, args.dpi, args.log_y)
    else:
        raise ValueError(
            f"Unrecognized CSV schema in {args.csv_file}: expected 'dataset' or 'sweep' column."
        )


if __name__ == "__main__":
    main()