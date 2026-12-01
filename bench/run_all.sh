#!/usr/bin/env bash
# Project 2: correctness checks, sanitizer logs, then reproducible benchmarks.
# Run from anywhere: bash bench/run_all.sh
# Phase 1 (checks): build, unit tests, sample diff for both --impl, --quiet,
#   tests/scripts, demo, and the ASan logs in logs/.
# Phase 2 (bench): seeded W1-W4 workloads, main vs stl, counters ON (totals and
#   M1 per-command averages/maxima) and OFF (timings), plus M5 bytes per element.
#   Commands are parsed before the clock starts. PUBLISH=1 copies CSVs to results/.
set -euo pipefail
export LC_ALL=C  # Stable decimal formatting and portable checksum-tool locale.

usage() {
    cat <<'HELP'
Usage: bash bench/run_all.sh [--smoke] [--checks-only] [--no-checks] [--help]

Default: checks, then W1 W2 W3 W4 at N=1000/10000/100000 subscriptions and
         W1 W3 at N=1000000, seed 42, events=min(EVENTS_CAP, max(1000, N/10)),
         main+stl, median of RUNS timed runs (LARGE_RUNS at N >= LARGE_SIZE).
         One COUNTERS=ON build and one COUNTERS=OFF build.
         W4 = worst case for the price index: N thresholds on one item,
         inserted in sorted order, then prices falling step by step.
--smoke:       checks, then W1-W4 at N=100, 20 events.
--checks-only: run only the correctness checks and ASan logs.
--no-checks:   skip the checks and benchmark only.

Optional environment variables:
  SIZES="1000 10000"       Subscription counts (overrides default/smoke sizes)
  WORKLOADS="W1 W3"        Workloads to generate
  SEED=42                  Generator seed, recorded in manifest.csv
  RUNS=5                   Timed runs per measurement
  LARGE_SIZE=1000000       Sizes at or above this use LARGE_RUNS and LARGE_WORKLOADS
  LARGE_RUNS=1             Timed runs for large sizes (one 1M run takes about a minute)
  LARGE_WORKLOADS="W1 W3"  Workloads run at large sizes (W2 at 1M needs too much memory)
  EVENTS_CAP=10000         Most events per workload (keeps 1M runs to minutes, not hours)
  PUBLISH=0                Set to 1 to copy the CSVs to results/ (overwrites results.csv)
  IMPL=both                both, main, or stl
  TEAM=team6               CSV team label (letters, digits, underscore or dash)
  INBOX=10                 Inbox capacity
  JOBS=4                   Build parallelism
  COUNTER_MODES="ON OFF"   ON for operation counts, OFF for pure timings
  BUILD_BASE=build-bench    Build directories are BUILD_BASE-on and -off
  OUTPUT_BASE=results/runs  A new uniquely named result directory per invocation
  WORKLOAD_BASE=bench/workloads  Generated inputs, separated by run
  KEEP_WORKLOADS=1          Set to 0 to remove only this run's inputs on success

The script can run from any working directory. It locates the project using its
own bench/ location. Full runs may take substantial time and memory.
HELP
}

smoke=0
checks=1
bench=1
for arg in "$@"; do
    case "$arg" in
        --smoke) smoke=1 ;;
        --checks-only) bench=0 ;;
        --no-checks) checks=0 ;;
        --help|-h) usage; exit 0 ;;
        *) printf 'Unknown argument: %s\n' "$arg" >&2; usage >&2; exit 2 ;;
    esac
done

script_dir=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
project_root=$(CDPATH= cd -- "$script_dir/.." && pwd)
cd "$project_root"
if [[ ! -f CMakeLists.txt || ! -f tools/gen_alerts.cpp || ! -f bench/bench.cpp ]]; then
    printf 'Install this script at <project>/bench/run_all.sh before running it.\n' >&2
    exit 2
fi
command -v cmake >/dev/null 2>&1 || { printf 'cmake is required.\n' >&2; exit 2; }

if [[ $smoke == 1 ]]; then
    default_sizes='100'
else
    default_sizes='1000 10000 100000 1000000'  # 1M runs only LARGE_WORKLOADS
fi
sizes_text=${SIZES:-$default_sizes}
workloads_text=${WORKLOADS:-'W1 W2 W3 W4'}
modes_text=${COUNTER_MODES:-'ON OFF'}
# read -a splits whitespace without interpreting shell commands or expanding globs.
read -r -a sizes <<< "$sizes_text"
read -r -a workloads <<< "$workloads_text"
read -r -a modes <<< "$modes_text"
seed=${SEED:-42}
runs=${RUNS:-5}
large_size=${LARGE_SIZE:-1000000}
large_runs=${LARGE_RUNS:-1}
large_workloads_text=${LARGE_WORKLOADS:-'W1 W3'}
events_cap=${EVENTS_CAP:-10000}
impl=${IMPL:-both}
team=${TEAM:-team6}
inbox=${INBOX:-10}
jobs=${JOBS:-4}
keep=${KEEP_WORKLOADS:-1}
build_base=${BUILD_BASE:-build-bench}
output_base=${OUTPUT_BASE:-results/runs}
workload_base=${WORKLOAD_BASE:-bench/workloads}

positive_integer() { [[ "$1" =~ ^[1-9][0-9]*$ && ${#1} -le 9 ]]; }
for value in "${sizes[@]}" "$inbox" "$jobs" "$runs" "$large_size" "$large_runs" "$events_cap"; do
    if ! positive_integer "$value"; then
        printf 'Expected a positive integer of at most nine digits: %s\n' "$value" >&2
        exit 2
    fi
done
if [[ ! "$seed" =~ ^[0-9]+$ || ${#seed} -gt 9 ]]; then
    printf 'SEED must contain at most nine decimal digits.\n' >&2; exit 2
fi
case "$impl" in both|main|stl) ;; *) printf 'IMPL must be both, main, or stl.\n' >&2; exit 2 ;; esac
case "$keep" in 0|1) ;; *) printf 'KEEP_WORKLOADS must be 0 or 1.\n' >&2; exit 2 ;; esac
if [[ ! "$team" =~ ^[a-zA-Z0-9_-]+$ ]]; then
    printf 'TEAM must contain only letters, digits, underscores or dashes.\n' >&2; exit 2
fi
for workload in "${workloads[@]}"; do
    case "$workload" in W1|W2|W3|W4) ;; *) printf 'Unknown workload: %s\n' "$workload" >&2; exit 2 ;; esac
done
for mode in "${modes[@]}"; do
    case "$mode" in ON|OFF) ;; *) printf 'COUNTER_MODES must contain ON and/or OFF.\n' >&2; exit 2 ;; esac
done
for path_value in "$build_base" "$output_base" "$workload_base"; do
    if [[ "$path_value" == *','* || "$path_value" == *$'\n'* ]]; then
        printf 'Directory settings must not contain commas or newlines.\n' >&2; exit 2
    fi
done

# ---------- Phase 1: correctness checks and sanitizer logs ----------
fail() { printf 'CHECK FAILED: %s\n' "$1" >&2; exit 1; }
same_as() {  # same_as <expected-file> <command...>: output minus STATS must match
    local expected=$1; shift
    "$@" | grep -v '^STATS' | diff - "$expected" > /dev/null
}
run_checks() {
    printf 'Checks: Release build and unit tests...\n'
    cmake -S . -B build > /dev/null
    cmake --build build -j > /dev/null
    ./build/tests > /dev/null || fail './build/tests'

    for which in main stl; do
        printf 'Checks: sample, scripts and demo with --impl=%s...\n' "$which"
        same_as samples/p2_demo.expected.txt ./build/app --impl="$which" samples/p2_demo.txt \
            || fail "sample diff (--impl=$which)"
        for input in tests/scripts/[0-9]*.txt; do
            case "$input" in *.expected.txt) continue ;; esac
            same_as "${input%.txt}.expected.txt" ./build/app --impl="$which" "$input" \
                || fail "$input (--impl=$which)"
        done
        same_as demo/demo.expected.txt ./build/app --impl="$which" demo/demo.txt \
            || fail "demo diff (--impl=$which)"
    done

    printf 'Checks: --quiet prints only STATS lines...\n'
    extra=$(./build/app --quiet < samples/p2_demo.txt | grep -vc '^STATS' || true)
    [[ "$extra" == 0 ]] || fail "--quiet printed $extra non-STATS lines"

    mkdir -p logs
    printf 'Checks: AddressSanitizer build and logs...\n'
    if cmake -S . -B build-asan -DSANITIZE=ON > logs/asan_build.txt 2>&1 \
        && cmake --build build-asan -j >> logs/asan_build.txt 2>&1; then
        rm -f logs/asan_build.txt
        ./build-asan/tests > logs/asan_tests.txt 2>&1 || fail 'ASan tests (see logs/asan_tests.txt)'
        ./build-asan/app --quiet < samples/p2_demo.txt > logs/asan_app.txt 2>&1 \
            || fail 'ASan app run (see logs/asan_app.txt)'
        if grep -q 'ERROR: \(Address\|Leak\)Sanitizer\|runtime error' logs/asan_tests.txt logs/asan_app.txt; then
            fail 'sanitizer reported an error (see logs/)'
        fi
        printf 'Checks passed. ASan logs: logs/asan_tests.txt logs/asan_app.txt\n\n'
    elif command -v valgrind > /dev/null 2>&1; then
        # Some machines (for example SCU ECC) ship GCC without the ASan runtime.
        # The handout accepts Valgrind instead; run the Release build under it.
        rm -f logs/asan_build.txt
        printf 'Checks: AddressSanitizer is not available here; using Valgrind instead...\n'
        local vg=(valgrind --leak-check=full --show-leak-kinds=definite,indirect,possible
                  --errors-for-leak-kinds=definite,indirect --error-exitcode=1)
        "${vg[@]}" ./build/tests > logs/valgrind_tests.txt 2>&1 \
            || fail 'Valgrind reported errors or leaks in tests (see logs/valgrind_tests.txt)'
        "${vg[@]}" ./build/app --quiet samples/p2_demo.txt > logs/valgrind_app.txt 2>&1 \
            || fail 'Valgrind reported errors or leaks in the app (see logs/valgrind_app.txt)'
        printf 'Checks passed. Valgrind logs: logs/valgrind_tests.txt logs/valgrind_app.txt\n\n'
    else
        fail 'AddressSanitizer failed to build (see logs/asan_build.txt) and Valgrind is not installed'
    fi
}
if [[ $checks == 1 ]]; then run_checks; fi
if [[ $bench == 0 ]]; then exit 0; fi

# ---------- Phase 2: benchmarks ----------
read -r -a large_workloads <<< "$large_workloads_text"
is_large_workload() {
    local w
    for w in "${large_workloads[@]}"; do [[ "$w" == "$1" ]] && return 0; done
    return 1
}
# W4: worst case for the price index. Thresholds arrive in sorted order (a plain
# BST would become a chain), then the price falls step by step through them.
gen_w4() {  # gen_w4 <subscriptions> <events>
    awk -v n="$1" -v e="$2" 'BEGIN {
        for (i = 1; i <= n; i++) { c = 100000 + i; printf "SUB u%d items/w4/item0 below %d.%02d\n", i, int(c / 100), c % 100 }
        p = 100000 + n + 1; step = int(n / e); if (step < 1) step = 1
        for (j = 0; j < e; j++) { printf "PRICE items/w4/item0 %d.%02d\n", int(p / 100), p % 100; p -= step; if (p < 100) p = 100 }
    }'
}

mkdir -p "$output_base" "$workload_base"
run_dir=$(mktemp -d "$output_base/run-$(date -u +%Y%m%dT%H%M%SZ)-XXXXXX")
run_id=${run_dir##*/}
workload_dir="$workload_base/$run_id"
mkdir "$workload_dir"
status_file="$run_dir/status.txt"
printf 'RUNNING\n' > "$status_file"
trap 'result=$?; if [[ $result -ne 0 ]]; then printf "FAILED (exit %s); partial results retained\n" "$result" > "$status_file"; printf "Run failed. Inspect %s\n" "$run_dir" >&2; fi' EXIT

{
    printf 'started_utc=%s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    printf 'project_root=%s\nmode=%s\n' "$project_root" "$([[ $smoke == 1 ]] && printf smoke || printf full)"
    printf 'sizes=%s\nworkloads=%s\nseed=%s\n' "$sizes_text" "$workloads_text" "$seed"
    printf 'impl=%s\nteam=%s\ninbox=%s\ntimed_runs=%s\n' "$impl" "$team" "$inbox" "$runs"
    printf 'large_size=%s\nlarge_runs=%s\nlarge_workloads=%s\nevents_cap=%s\n' "$large_size" "$large_runs" "$large_workloads_text" "$events_cap"
    printf 'counter_modes=%s\n' "$modes_text"
    printf 'timing=Release -O2, SANITIZE=OFF; commands are parsed before the clock starts\n'
    printf 'N=number of generated SUB commands; kit CSV n=number of replayed commands\n'
    uname -a
    if command -v sw_vers >/dev/null 2>&1; then sw_vers; fi
    if command -v sysctl >/dev/null 2>&1; then
        sysctl -n machdep.cpu.brand_string 2>/dev/null || true
        sysctl -n hw.memsize 2>/dev/null || true
    fi
    cmake --version
    printf '\nInput source SHA-256 checksums:\n'
    if command -v shasum >/dev/null 2>&1; then
        find include/team6 include/kit bench tools -type f \( -name '*.h' -o -name '*.cpp' -o -name '*.sh' \) -exec shasum -a 256 {} \;
    fi
} > "$run_dir/metadata.txt"

printf 'Results: %s\n' "$run_dir"
first_build=''
for mode in "${modes[@]}"; do
    lower_mode=$(printf '%s' "$mode" | tr '[:upper:]' '[:lower:]')
    build_dir="$build_base-$lower_mode"
    printf 'Building Release, counters %s...\n' "$mode"
    cmake -S . -B "$build_dir" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_FLAGS_RELEASE=-O2 -DSANITIZE=OFF -DCOUNTERS="$mode" \
        > "$run_dir/configure-$lower_mode.log" 2>&1
    cmake --build "$build_dir" --target bench gen_alerts --parallel "$jobs" \
        > "$run_dir/build-$lower_mode.log" 2>&1
    "$build_dir/bench" --help > "$run_dir/bench-help-$lower_mode.txt"
    cp "$build_dir/CMakeCache.txt" "$run_dir/CMakeCache-$lower_mode.txt"
    # Compiler details come from the compiler CMake actually selected.
    compiler=$(sed -n 's/^CMAKE_CXX_COMPILER:FILEPATH=//p' "$build_dir/CMakeCache.txt")
    if [[ -z "$compiler" ]]; then
        compiler=$(sed -n 's/^CMAKE_CXX_COMPILER:STRING=//p' "$build_dir/CMakeCache.txt")
    fi
    if [[ -n "$compiler" ]]; then "$compiler" --version > "$run_dir/compiler-$lower_mode.txt"; fi
    if [[ -z "$first_build" ]]; then first_build=$build_dir; fi
done

manifest="$run_dir/manifest.csv"
printf 'workload,subscriptions,events,seed,replay_commands,input_file,sha256\n' > "$manifest"
for workload in "${workloads[@]}"; do
    for subscriptions in "${sizes[@]}"; do
        runs_here=$runs
        if [[ $subscriptions -ge $large_size ]]; then
            if ! is_large_workload "$workload"; then
                printf 'Skipping %s at N=%s (not in LARGE_WORKLOADS)\n' "$workload" "$subscriptions"
                continue
            fi
            runs_here=$large_runs
        fi
        if [[ $smoke == 1 ]]; then
            events=20
        else
            events=$((subscriptions / 10))
            if [[ $events -lt 1000 ]]; then events=1000; fi
            if [[ $events -gt $events_cap ]]; then events=$events_cap; fi
        fi
        input_file="$workload_dir/${workload}_subs${subscriptions}_events${events}_seed${seed}.txt"
        printf 'Generating %s: %s subscriptions, %s events...\n' "$workload" "$subscriptions" "$events"
        if [[ "$workload" == W4 ]]; then
            gen_w4 "$subscriptions" "$events" > "$input_file"
        else
            "$first_build/gen_alerts" --workload "$workload" --subs "$subscriptions" \
                --events "$events" --seed "$seed" > "$input_file" 2>> "$run_dir/generator.log"
        fi
        actual_subs=$(awk '$1 == "SUB" { n++ } END { print n+0 }' "$input_file")
        if [[ "$actual_subs" -ne "$subscriptions" ]]; then
            printf 'Generator produced %s SUBs; expected %s. See generator.log.\n' "$actual_subs" "$subscriptions" >&2
            exit 1
        fi
        commands=$(awk 'NF && $1 !~ /^#/ && $1 != "STATS" { n++ } END { print n+0 }' "$input_file")
        digest=unavailable
        if command -v shasum >/dev/null 2>&1; then
            digest=$(shasum -a 256 "$input_file"); digest=${digest%% *}
        fi
        printf '%s,%s,%s,%s,%s,%s,%s\n' "$workload" "$subscriptions" "$events" "$seed" "$commands" "$input_file" "$digest" >> "$manifest"
        for mode in "${modes[@]}"; do
            lower_mode=$(printf '%s' "$mode" | tr '[:upper:]' '[:lower:]')
            build_dir="$build_base-$lower_mode"
            if [[ "$mode" == ON ]]; then csv="$run_dir/results.csv"; else csv="$run_dir/timings.csv"; fi
            printf 'Benchmarking %s, N=%s, counters %s, impl=%s...\n' "$workload" "$subscriptions" "$mode" "$impl"
            "$build_dir/bench" "$input_file" --workload "$workload" --impl "$impl" \
                --runs "$runs_here" --inbox "$inbox" --team "$team" --output "$csv" \
                >> "$run_dir/benchmark.log" 2>&1
            # M1: average and max work per command type (untimed, counters ON, below LARGE_SIZE)
            if [[ "$mode" == ON && $subscriptions -lt $large_size ]]; then
                printf 'M1 counts %s, N=%s...\n' "$workload" "$subscriptions"
                "$build_dir/bench" "$input_file" --workload "$workload" --impl "$impl" \
                    --inbox "$inbox" --team "$team" --m1 --output "$run_dir/m1.csv" \
                    >> "$run_dir/benchmark.log" 2>&1
            fi
        done
    done
done

# M5: bytes per stored element (from sizeof; no workload needed)
"$first_build/bench" --m5 --output "$run_dir/m5.csv" >> "$run_dir/benchmark.log" 2>&1

if [[ "$keep" == 0 ]]; then
    # This directory was created above specifically for this run.
    rm -r -- "$workload_dir"
fi
# Copy the finished CSVs to results/ only when asked (PUBLISH=1), so a run never
# silently overwrites the committed results/results.csv that plot.py reads
if [[ $smoke == 0 && "${PUBLISH:-0}" == 1 ]]; then
    cp "$run_dir/results.csv" results/results.csv 2>/dev/null || true
    cp "$run_dir/timings.csv" results/timings.csv 2>/dev/null || true
    cp "$manifest" results/manifest.csv
    cp "$run_dir/m1.csv" results/m1.csv 2>/dev/null || true
    cp "$run_dir/m5.csv" results/m5.csv
fi
printf 'COMPLETE\n' > "$status_file"
printf '\nComplete. Results and metadata: %s\n' "$run_dir"
printf 'results.csv: counters ON. timings.csv: counters OFF (if selected).\n'
if [[ $smoke == 0 && "${PUBLISH:-0}" == 1 ]]; then printf 'Copied results.csv, timings.csv, manifest.csv, m1.csv and m5.csv to results/.\n'; fi
printf 'Use manifest.csv to map kit CSV n (commands) to subscription count N.\n'
printf 'm1.csv: M1 average/max per command type. m5.csv: M5 bytes per element.\n'
