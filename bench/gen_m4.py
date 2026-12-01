#!/usr/bin/env python3
"""Generate adversarial Project 2 workloads for M4.

Usage:
    python bench/gen_m4.py --out-dir build-gcc

The output files are reproducible and intentionally target one structure:
M4_LIST stresses a popular subscriber list, M4_TOPIC stresses a long sibling
chain, and M4_PRICE inserts sorted price keys before a large range query.
"""

from __future__ import annotations

import argparse
from pathlib import Path


def write_list_workload(path: Path, subscribers: int, publications: int) -> None:
    topic = "news/hot"
    with path.open("w", encoding="utf-8", newline="\n") as out:
        for user_id in range(subscribers):
            out.write(f"SUB u{user_id} {topic}\n")
        for event_id in range(publications):
            out.write(f"PUB {topic} m{event_id}\n")


def write_topic_workload(path: Path, siblings: int, publications: int) -> None:
    # TopicTrie inserts each new child at the front of a sibling chain. Looking
    # up the first-created sibling therefore scans nearly the whole chain.
    target = "root/child00000"
    with path.open("w", encoding="utf-8", newline="\n") as out:
        for child_id in range(siblings):
            out.write(f"SUB u{child_id} root/child{child_id:05d}\n")
        for event_id in range(publications):
            out.write(f"PUB {target} m{event_id}\n")


def format_price(cents: int) -> str:
    return f"{cents // 100}.{cents % 100:02d}"


def write_price_workload(path: Path, thresholds: int) -> None:
    item = "items/phones/item0"
    # PriceKey orders by (-threshold, id). Descending thresholds therefore
    # arrive as monotonically increasing keys and exercise AVL rebalancing.
    first_threshold = 109_999
    with path.open("w", encoding="utf-8", newline="\n") as out:
        for index in range(thresholds):
            threshold = first_threshold - index
            out.write(
                f"SUB u{index} {item} below {format_price(threshold)}\n"
            )
        # Establish a previous price above all thresholds, then cross a large
        # contiguous threshold range in one update.
        out.write(f"PRICE {item} 1100.00\n")
        out.write(f"PRICE {item} 1000.00\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-dir", type=Path, default=Path("build"))
    parser.add_argument("--list-subs", type=int, default=100_000)
    parser.add_argument("--list-pubs", type=int, default=10)
    parser.add_argument("--siblings", type=int, default=10_000)
    parser.add_argument("--topic-pubs", type=int, default=1_000)
    parser.add_argument("--thresholds", type=int, default=100_000)
    args = parser.parse_args()

    for name in ("list_subs", "list_pubs", "siblings", "topic_pubs", "thresholds"):
        if getattr(args, name) <= 0:
            parser.error(f"--{name.replace('_', '-')} must be positive")

    args.out_dir.mkdir(parents=True, exist_ok=True)
    outputs = [
        (args.out_dir / "m4_list.txt", lambda p: write_list_workload(
            p, args.list_subs, args.list_pubs)),
        (args.out_dir / "m4_topic.txt", lambda p: write_topic_workload(
            p, args.siblings, args.topic_pubs)),
        (args.out_dir / "m4_price.txt", lambda p: write_price_workload(
            p, args.thresholds)),
    ]
    for path, writer in outputs:
        writer(path)
        print(f"Wrote {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
