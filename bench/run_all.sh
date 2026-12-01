#!/usr/bin/env bash
# Project 2: reproducible M2 scaling and main/STL replay comparisons.
# Install as bench/run_all.sh, then run: bash bench/run_all.sh
# This uses the current bench.cpp CLI. It does NOT implement M1 per-command
# averages/maxima, isolated structure comparisons, or M4/M5 measurements.
set -euo pipefail
export LC_ALL=C  # Stable decimal formatting and portable checksum-tool locale.

usage() {
    cat <<'HELP'
Usage: bash bench/run_all.sh [--smoke] [--help]

Default: W1 W2 W3, N=1000/10000/100000/1000000 subscriptions, seed 42,
         events=max(1000,N/10), main+stl, median of five timed runs.
         One COUNTERS=ON build and one COUNTERS=OFF build.
--smoke: W1 W2 W3, N=100 subscriptions, 20 events, same five-run method.

Optional environment variables:
  SIZES="1000 10000"       Subscription counts (overrides default/smoke sizes)
  WORKLOADS="W1 W3"        Workloads to generate
  SEED=42                  Generator seed, recorded in manifest.csv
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
for arg in "$@"; do
    case "$arg" in
        --smoke) smoke=1 ;;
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
    default_sizes='1000 10000 100000 1000000'
fi
sizes_text=${SIZES:-$default_sizes}
workloads_text=${WORKLOADS:-'W1 W2 W3'}
modes_text=${COUNTER_MODES:-'ON OFF'}
# read -a splits whitespace without interpreting shell commands or expanding globs.
read -r -a sizes <<< "$sizes_text"
read -r -a workloads <<< "$workloads_text"
read -r -a modes <<< "$modes_text"
seed=${SEED:-42}
impl=${IMPL:-both}
team=${TEAM:-team6}
inbox=${INBOX:-10}
jobs=${JOBS:-4}
keep=${KEEP_WORKLOADS:-1}
build_base=${BUILD_BASE:-build-bench}
output_base=${OUTPUT_BASE:-results/runs}
workload_base=${WORKLOAD_BASE:-bench/workloads}

positive_integer() { [[ "$1" =~ ^[1-9][0-9]*$ && ${#1} -le 9 ]]; }
for value in "${sizes[@]}" "$inbox" "$jobs"; do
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
    case "$workload" in W1|W2|W3) ;; *) printf 'Unknown workload: %s\n' "$workload" >&2; exit 2 ;; esac
done
for mode in "${modes[@]}"; do
    case "$mode" in ON|OFF) ;; *) printf 'COUNTER_MODES must contain ON and/or OFF.\n' >&2; exit 2 ;; esac
done
for path_value in "$build_base" "$output_base" "$workload_base"; do
    if [[ "$path_value" == *','* || "$path_value" == *$'\n'* ]]; then
        printf 'Directory settings must not contain commas or newlines.\n' >&2; exit 2
    fi
done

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
    printf 'impl=%s\nteam=%s\ninbox=%s\ntimed_runs=5\n' "$impl" "$team" "$inbox"
    printf 'counter_modes=%s\n' "$modes_text"
    printf 'timing=Release -O2, SANITIZE=OFF; bench.cpp includes execute(line) parsing\n'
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
        if [[ $smoke == 1 ]]; then
            events=20
        else
            events=$((subscriptions / 10))
            if [[ $events -lt 1000 ]]; then events=1000; fi
        fi
        input_file="$workload_dir/${workload}_subs${subscriptions}_events${events}_seed${seed}.txt"
        printf 'Generating %s: %s subscriptions, %s events...\n' "$workload" "$subscriptions" "$events"
        "$first_build/gen_alerts" --workload "$workload" --subs "$subscriptions" \
            --events "$events" --seed "$seed" > "$input_file" 2>> "$run_dir/generator.log"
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
                --runs 5 --inbox "$inbox" --team "$team" --output "$csv" \
                >> "$run_dir/benchmark.log" 2>&1
        done
    done
done

if [[ "$keep" == 0 ]]; then
    # This directory was created above specifically for this run.
    rm -r -- "$workload_dir"
fi
printf 'COMPLETE\n' > "$status_file"
printf '\nComplete. Results and metadata: %s\n' "$run_dir"
printf 'results.csv: counters ON. timings.csv: counters OFF (if selected).\n'
printf 'Use manifest.csv to map kit CSV n (commands) to subscription count N.\n'
printf 'M1 per-command averages/maxima are not generated by the current bench.cpp.\n'
