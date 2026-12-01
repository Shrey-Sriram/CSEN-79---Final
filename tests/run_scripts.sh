#!/bin/sh
# Runs every tests/scripts/NN_name.txt through the app and diffs it against NN_name.expected.txt
# Usage (from the repo root): sh tests/run_scripts.sh [--impl=main|stl]
app=./build/app
fail=0
for input in tests/scripts/[0-9]*.txt; do
    case "$input" in *.expected.txt) continue ;; esac
    expected="${input%.txt}.expected.txt"
    if "$app" "$@" < "$input" | grep -v '^STATS' | diff - "$expected" > /dev/null; then
        echo "PASS $input"
    else
        echo "FAIL $input"
        "$app" "$@" < "$input" | grep -v '^STATS' | diff - "$expected"
        fail=1
    fi
done
exit $fail
