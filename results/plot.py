#!/usr/bin/env python3
"""Create the project's M2 scaling and M3 alternative-comparison plots.

Usage from the repository root:
    python results/plot.py
    python results/plot.py --csv results/results.csv --out results/plots

M2 uses the whole-app `main` and `stl` rows. M3 uses one-at-a-time hybrid
rows (`stl_list`, `stl_topics`, `stl_price`) against the all-custom `main`
baseline. Existing CSV files without those hybrid rows can still produce M2;
M3 is skipped with an explanatory message until the variants are benchmarked.
"""

from __future__ import annotations

import argparse
import csv
import math
import sys
from pathlib import Path
from typing import Any


STRUCTURES = {
    "list": {
        "label": "DList vs std::list",
        "stl_label": "std::list",
        "impl": "stl_list",
        "workload": "W2",  # Hot topic stresses subscriber-list traversal.
        "extra_prefix": "sub_list",
    },
    "topics": {
        "label": "TopicTrie vs unordered_map",
        "stl_label": "unordered_map",
        "impl": "stl_topics",
        "workload": "W1",  # Realistic hierarchical publications and subscriptions.
        "extra_prefix": "topics",
    },
    "price": {
        "label": "AvlTree vs std::map",
        "stl_label": "std::map",
        "impl": "stl_price",
        "workload": "W3",  # Price-threshold storm.
        "extra_prefix": "price_index",
    },
}


def number(row: dict[str, str], name: str, default: float = 0.0) -> float:
    try:
        value = float(row.get(name, ""))
        return value if math.isfinite(value) else default
    except (TypeError, ValueError):
        return default


def x_value(row: dict[str, str]) -> float:
    """Prefer actual subscription count when a richer CSV provides it."""
    subscriptions = number(row, "subscriptions", -1)
    if subscriptions > 0:
        return subscriptions
    subscriptions = parse_extra(row.get("extra", "")).get("input_subscriptions", -1)
    if subscriptions > 0:
        return subscriptions
    return number(row, "n")


def parse_extra(raw: str) -> dict[str, float]:
    result: dict[str, float] = {}
    for item in raw.split(";"):
        key, sep, value = item.partition("=")
        if not sep:
            continue
        try:
            result[key.strip()] = float(value.strip())
        except ValueError:
            continue
    return result


def read_rows(path: Path) -> list[dict[str, Any]]:
    with path.open("r", newline="", encoding="utf-8-sig") as source:
        rows = list(csv.DictReader(source))
    # Normalize the common fields while preserving raw CSV column values.
    for row in rows:
        row["workload"] = row.get("workload", "").upper()
        row["impl"] = row.get("impl", "").lower()
        row["operation"] = row.get("operation", "replay").lower()
        row["_extra"] = parse_extra(row.get("extra", ""))
        row["_has_input_subscriptions"] = (
            number(row, "subscriptions", -1) > 0
            or row["_extra"].get("input_subscriptions", 0) > 0
        )
        # Older W2/W3 rows predate the explicit input-size metadata, but the
        # generator used exactly 10% as many events as subscriptions.
        if not row["_has_input_subscriptions"] and row["workload"] in ("W2", "W3"):
            command_count = number(row, "n")
            inferred = command_count * 10.0 / 11.0
            if command_count > 0 and abs(inferred - round(inferred)) < 1e-6:
                row["_x"] = round(inferred)
                row["_has_input_subscriptions"] = True
            else:
                row["_x"] = number(row, "n")
        else:
            row["_x"] = x_value(row)
        row["_median_ns"] = number(row, "median_ns")
        row["_ns_per_op"] = number(row, "ns_per_op")
        row["_comparisons"] = number(row, "comparisons")
        row["_visits"] = number(row, "visits")
    return rows


def latest_rows(rows: list[dict[str, Any]]) -> list[dict[str, Any]]:
    """If measurements were appended again, keep the latest row per series."""
    latest: dict[tuple[str, str, str, float], dict[str, Any]] = {}
    for row in rows:
        key = (row["workload"], row["impl"], row["operation"], row["_x"])
        latest[key] = row
    return list(latest.values())


def positive_series(rows: list[dict[str, Any]], field: str) -> tuple[list[float], list[float]]:
    pairs = sorted(
        (row["_x"], row[field]) for row in rows
        if row["_x"] > 0 and row[field] > 0
    )
    return [pair[0] for pair in pairs], [pair[1] for pair in pairs]


def make_m2(rows: list[dict[str, Any]], output_dir: Path, plt: Any) -> int:
    made = 0
    for workload in ("W1", "W2", "W3"):
        subset = [
            row for row in rows
            if row["workload"] == workload
            and row["operation"] == "replay"
            and row["impl"] in ("main", "stl")
            and row["_has_input_subscriptions"]
        ]
        # Keep the two policy lines paired by size. Historical STL rows with
        # zero comparisons predate the comparator/hash instrumentation and
        # would make both their operation counts and counter-enabled timings
        # misleading, so do not plot those points.
        by_impl = {
            impl: {row["_x"]: row for row in subset if row["impl"] == impl}
            for impl in ("main", "stl")
        }
        common_sizes = sorted(set(by_impl["main"]) & set(by_impl["stl"]))
        valid_sizes = [
            n for n in common_sizes
            if by_impl["stl"][n]["_comparisons"] > 0
            and number(by_impl["stl"][n], "runs") == 5
            and number(by_impl["main"][n], "runs") == 5
        ]
        subset = [by_impl[impl][n] for n in valid_sizes for impl in ("main", "stl")]
        if not subset:
            print(f"M2 {workload} skipped: no paired 5-run rows with corrected STL "
                  "comparison counters; rerun after rebuilding.")
            continue
        if max(valid_sizes) < 1_000_000:
            print(f"M2 {workload}: no 1,000,000-scale point yet; the plot shows "
                  "only collected sizes.")

        fig, axes = plt.subplots(1, 2, figsize=(12, 5.2), constrained_layout=True)
        for impl, label, marker in (("main", "Hand-built (main)", "o"),
                                    ("stl", "STL alternatives", "s")):
            series = [row for row in subset if row["impl"] == impl]
            xs, times = positive_series(series, "_ns_per_op")
            if xs:
                axes[0].plot(xs, times, marker=marker, linewidth=2, label=label)

            xs, comparisons = positive_series(series, "_comparisons")
            if xs:
                axes[1].plot(xs, comparisons, marker=marker, linewidth=2,
                             label=f"{label}: comparisons")
            xs, visits = positive_series(series, "_visits")
            if xs:
                axes[1].plot(xs, visits, marker=marker, linestyle="--", linewidth=1.8,
                             label=f"{label}: visits")

        axes[0].set_title("Replay time per command")
        x_label = "N (subscriptions)"
        axes[0].set_xlabel(x_label)
        axes[0].set_ylabel("Time per command (ns)")
        axes[0].set_xscale("log")
        axes[0].set_yscale("log")
        axes[0].grid(True, which="both", alpha=0.25)
        axes[0].legend()

        axes[1].set_title("Recorded operation counts per replay")
        axes[1].set_xlabel(x_label)
        axes[1].set_ylabel("Count (comparisons or visits)")
        axes[1].set_xscale("log")
        axes[1].set_yscale("log")
        axes[1].grid(True, which="both", alpha=0.25)
        axes[1].legend(fontsize="small")

        fig.suptitle(f"M2 — {workload} scaling: hand-built vs STL policy")
        path = output_dir / f"M2_{workload}.png"
        fig.savefig(path, dpi=180)
        plt.close(fig)
        print(f"Wrote {path}")
        made += 1

    return made


def make_m3(rows: list[dict[str, Any]], output_dir: Path, plt: Any,
            target_n: float) -> bool:
    replay_rows = [row for row in rows if row["operation"] == "replay"]
    panels: list[tuple[str, str, dict[str, Any], dict[str, Any], float]] = []

    for key, spec in STRUCTURES.items():
        workload = spec["workload"]
        available = [
            row for row in replay_rows
            if row["workload"] == workload
            and row["impl"] in ("main", spec["impl"])
        ]
        sizes = sorted({row["_x"] for row in available})
        if not sizes:
            continue
        # Use the nearest measured size to the requested N (log distance).
        chosen_n = min(sizes, key=lambda n: abs(math.log(n / target_n)))
        main_rows = [row for row in available
                     if row["impl"] == "main" and row["_x"] == chosen_n
                     and number(row, "runs") == 5]
        alt_rows = [row for row in available
                    if row["impl"] == spec["impl"] and row["_x"] == chosen_n
                    and number(row, "runs") == 5]
        if not main_rows or not alt_rows:
            continue
        panels.append((key, workload, main_rows[-1], alt_rows[-1], chosen_n))

    if len(panels) < 3:
        missing = [
            f"{spec['impl']} ({spec['workload']})"
            for key, spec in STRUCTURES.items()
            if not any(panel[0] == key for panel in panels)
        ]
        print("M3 plot not written; missing one-at-a-time rows: " + ", ".join(missing))
        print("Collect them with bench --impl all for the relevant W1/W2/W3 inputs.")
        return False

    fig, axes = plt.subplots(1, 3, figsize=(13, 5.2), constrained_layout=True)
    for ax, (key, workload, main, alt, n) in zip(axes, panels):
        spec = STRUCTURES[key]
        base_time = main["_median_ns"]
        alt_time = alt["_median_ns"]
        ratio = alt_time / base_time if base_time > 0 else float("nan")
        # CSV `n` is the total command count (subscriptions + events), while
        # `chosen_n` is the subscription count used to select the M3 scale.
        # Divide by total commands to match the axis label and M2 metric.
        base_per_command = number(main, "ns_per_op")
        alt_per_command = number(alt, "ns_per_op")
        bars = ax.bar(["All custom", "One STL swap"],
                      [base_per_command, alt_per_command],
                      color=["#376996", "#82c0a8"], width=0.62)
        ax.set_title(f"{spec['label']}\n{workload}, N={n:,.0f}")
        ax.set_ylabel("Whole-app replay time per command (ns)")
        ax.grid(axis="y", alpha=0.25)
        ax.set_ylim(0, max(base_per_command, alt_per_command) * 1.2)
        ax.bar_label(
            bars,
            labels=[f"{base_per_command:,.0f}", f"{alt_per_command:,.0f}"],
            padding=3,
            fontsize=8,
        )
        ax.text(0.5, 0.96, f"{spec['stl_label']} / custom = {ratio:.3f}×",
                transform=ax.transAxes, ha="center", va="top", fontsize=9,
                bbox={"facecolor": "white", "edgecolor": "none", "alpha": 0.85, "pad": 2})

    fig.suptitle("M3 — Replace one structure at a time (other structures stay custom)")
    fig.text(0.5, -0.02,
             "Each bar is whole-application time; the selected structure is identified by the hybrid policy.",
             ha="center", fontsize=9)
    path = output_dir / "M3_alternative_comparison.png"
    fig.savefig(path, dpi=180, bbox_inches="tight")
    plt.close(fig)
    print(f"Wrote {path}")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--csv", type=Path, default=Path("results/results.csv"),
                        help="benchmark CSV (default: results/results.csv)")
    parser.add_argument("--out", type=Path, default=Path("results/plots"),
                        help="plot output directory (default: results/plots)")
    parser.add_argument("--m3-n", type=float, default=100000,
                        help="target N for M3; nearest recorded size is used (default: 100000)")
    args = parser.parse_args()

    if not args.csv.is_file():
        parser.error(f"CSV not found: {args.csv}")
    try:
        import matplotlib.pyplot as plt
    except ImportError:
        print("This script needs matplotlib. Install it with: python -m pip install matplotlib",
              file=sys.stderr)
        return 2

    args.out.mkdir(parents=True, exist_ok=True)
    rows = latest_rows(read_rows(args.csv))
    if not rows:
        print(f"No benchmark rows found in {args.csv}", file=sys.stderr)
        return 1

    m2_count = make_m2(rows, args.out, plt)
    if not m2_count:
        print("No M2 main/stl replay rows found.", file=sys.stderr)
    make_m3(rows, args.out, plt, args.m3_n)

    if any(row["impl"] == "stl" and row["_comparisons"] == 0 for row in rows):
        print("Note: some STL rows have zero comparison counters; regenerate those rows "
              "after rebuilding with the updated STL comparison instrumentation.")
    return 0 if m2_count else 1


if __name__ == "__main__":
    raise SystemExit(main())
