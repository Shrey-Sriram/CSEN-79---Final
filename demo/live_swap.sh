#!/usr/bin/env bash
# Live swap for the demo: replay the same W2 (hot topic) workload with the
# hand-built structures, then with the STL alternatives, and show STATS change.
# Usage (from the repo root, after building): bash demo/live_swap.sh [subscriptions]
set -euo pipefail
cd "$(dirname "$0")/.."

subs=${1:-10000}
events=$((subs / 10 < 1000 ? 1000 : subs / 10))
input="bench/workloads/live_swap_w2_${subs}.txt"

mkdir -p bench/workloads
if [[ ! -f "$input" ]]; then
    ./build/gen_alerts --workload W2 --subs "$subs" --events "$events" --seed 42 > "$input"
    echo "STATS" >> "$input"
fi
echo "W2 hot topic: $subs subscriptions, $events events, seed 42 ($(wc -l < "$input" | tr -d ' ') commands)"

for impl in main stl; do
    echo
    echo "== ./build/app --quiet --impl=$impl $input"
    start=$(date +%s)
    ./build/app --quiet --impl="$impl" "$input"
    end=$(date +%s)
    echo "(about $((end - start)) s)"
done
