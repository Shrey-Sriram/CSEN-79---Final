# Subscription Alert Service

CSEN 79 final project, Project 2. Team 6's C++17 command-line application lets users subscribe to hierarchical topics and item-price thresholds. Publications can arrive immediately or wait for a daily or interval delivery. A simulated clock advances through `TICK`, each user's inbox retains the last K alerts, and history retains the full activity record.

The application supports two app implementations: hand-built data structures (`main`) and standard-library wrappers (`stl`). The benchmark also provides hybrid policies that replace one structure at a time. All policies execute the same delivery logic.

## Build

Requirements: a C++17 compiler and CMake 3.16 or later. Bash is needed for benchmark automation. Plotting needs Python 3.10+ and matplotlib. The supplied process-memory measurement script needs Windows PowerShell and a Windows benchmark executable. Run the commands below from the repository root unless stated otherwise.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

The default build uses `-O2 -Wall -Wextra` with operation counters enabled. It produces:

| Executable | Purpose |
| --- | --- |
| `build/app` | Subscription alert service |
| `build/tests` | Combined doctest unit and application tests |
| `build/bench` | Workload replay benchmark |
| `build/gen_alerts` | Seeded Project 2 workload generator |
| `build/gen_orderbook` | Project 1 generator retained from the starter kit; not used for this project |

To configure and build in one shell command:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
```

## Run the application

```sh
./build/app < samples/p2_demo.txt
./build/app --impl=stl samples/p2_demo.txt
./build/app --impl=main --inbox 3 samples/p2_demo.txt
./build/app --quiet samples/p2_demo.txt
```

With no input file, the app reads standard input. It can also accept typed commands; end input with Ctrl-D on macOS/Linux.

| App option | Meaning |
| --- | --- |
| `--impl=main` | Hand-built DList, TopicTrie, and AvlTree; default |
| `--impl=stl` | `std::list`, hash-map topic index, and `std::map` wrappers |
| `--inbox K` | Positive inbox capacity; default 10 |
| `--quiet` | Suppress all output except explicitly requested `STATS` lines |
| `[file]` | Read commands from a file instead of standard input |

The app accepts `main` and `stl`; `alt` is not a supported flag value. The benchmark has separate `both` and `all` options, plus hybrid policies described below. These are benchmark options, not additional app flags.

## Commands and delivery rules

| Command | Action |
| --- | --- |
| `SUB <user> <topic>` | Subscribe for immediate publications |
| `SUB <user> <topic> at <HH:MM>` | Hold publications for a daily delivery |
| `SUB <user> <topic> every <hours>` | Hold publications for recurring interval deliveries |
| `SUB <user> <item> below <price>` | Subscribe to price-threshold crossings |
| `UNSUB <user> <topic>` | Remove that exact subscription and discard its held publications |
| `PUB <topic> <message>` | Publish the rest of the line as the message |
| `PRICE <item> <price>` | Update an item's price and deliver crossed-threshold alerts |
| `TICK <minutes>` | Advance simulated time and process every due delivery |
| `INBOX <user> [n]` | Print the last n retained alerts, oldest first, then `END` |
| `HISTORY <user> [n]` | Print full history, or its last n entries, then `END` |
| `STATS` | Print application state and structure counters |

Key rules:

- The clock starts at `D0 00:00`. Prices use integer cents and print with two decimal places.
- A subscription to `news/sports` also matches `news/sports/soccer`.
- A second subscription to the same exact topic prints an error. `below` cannot be combined with `at` or `every`.
- Each publication reaches a user at most once. The most specific matching subscription decides its delivery mode.
- Price alerts fire when `new price < threshold <= previous price`. The first price counts as a drop from infinity. Subscriptions remain active and can fire again after the price rises to the threshold or above and then falls below it.
- Daily delivery starts at the first specified time strictly after now. Interval delivery starts one interval after subscribing.
- Deliveries sharing a due time follow subscription creation order. Held publications retain publish order.
- Inbox trimming never removes history. Blank lines and comment lines starting with `#` are ignored.

`docs/OUTPUT_FORMAT.md` and `samples/p2_demo.expected.txt` define the exact command/output behavior. Following the project cheatsheet, use those rules where the original PDF differs.

## Data structures

| Responsibility | `main` | `stl` |
| --- | --- | --- |
| Subscriber IDs at each topic | `DList<SubId>` | `StlList<SubId>` wrapping `std::list` |
| Topic hierarchy and prefix matching | `TopicTrie<SubList>` | `StlTrie<SubList>` wrapping a hash map of full paths |
| Per-item ordered price thresholds | `AvlTree<PriceKey, SubId>` | `StlMap<PriceKey, SubId>` wrapping `std::map` |

`Impls.h` selects these types for `AlertService<Impl>`. DList saves node handles for removal without a list scan. TopicTrie follows path segments. AvlTree maintains balanced search-tree order for threshold range queries.

Both policies use a custom `RingBuffer` for inboxes, `std::unordered_map` for user/subscription/item lookup, vectors for publications and history, and a min-priority queue for scheduled deliveries. Price keys sort by negative threshold and then subscription ID. Publication recipients use `std::sort` on deciding subscription IDs to enforce creation order.

## Tests

```sh
./build/tests
```

Tests cover the custom structures, parser, STL wrappers, starter-kit helpers, and application behavior. `tests/test_main.cpp` provides the single doctest runner.

Check the starter sample under both policies:

```sh
for impl in main stl; do
    ./build/app --impl="$impl" < samples/p2_demo.txt \
        | grep -v '^STATS' \
        | diff - samples/p2_demo.expected.txt
done
```

No diff output means a match. Run the delivery-rule scripts too:

```sh
sh tests/run_scripts.sh --impl=main
sh tests/run_scripts.sh --impl=stl
```

The script suite covers subscription errors, most-specific matching, price re-arming and alert order, daily/interval schedules, unsubscribe cancellation, and inbox/history output. Its runner uses `./build/app`, so build that executable before running it.

## Sanitizer checks

Run these again after the final code and tests are complete. Keep sanitizer builds separate from performance builds.

```sh
cmake -S . -B build-asan -DSANITIZE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-asan -j
mkdir -p logs
./build-asan/tests > logs/asan_tests.txt 2>&1
./build-asan/app --impl=main --quiet < samples/p2_demo.txt > logs/asan_app.txt 2>&1
./build-asan/app --impl=stl --quiet < samples/p2_demo.txt > logs/asan_app_stl.txt 2>&1
```

Confirm every command exits successfully and inspect the complete logs for AddressSanitizer/UBSan diagnostics. If a fresh build needs Clang explicitly, configure a new build directory with `-DCMAKE_CXX_COMPILER=clang++`. Validate the final submission on SCU ECC as directed by the cheatsheet.

## Generate a benchmark workload

```sh
mkdir -p bench/workloads results
./build/gen_alerts --workload W1 --subs 100000 --events 10000 --seed 42 \
    > bench/workloads/w1_100k.txt
```

| Workload | Purpose |
| --- | --- |
| W1 | Realistic topic popularity following a Zipf distribution |
| W2 | Hot-topic workload with many users following `news/world` |
| W3 | Price storm with most thresholds on one item and repeated price drops |
| W4 | Price-index worst case: N thresholds on one item inserted in sorted order, then the price falls through them (generated inside `bench/run_all.sh`) |

Keep the generator arguments and seed with every measurement. Large generated workloads are ignored by Git; preserve the commands, checksums, CSV results, and plots instead.

## Run one benchmark

```sh
./build/bench bench/workloads/w1_100k.txt \
    --workload W1 --impl both --runs 5 --inbox 10 \
    --team team6 --output results/results.csv
```

The benchmark appends CSV rows. Use a new output filename to separate experiments.

| Benchmark option | Default |
| --- | --- |
| `<input-file>` | Required |
| `--workload LABEL` | `custom`; use W1/W2/W3 or an M4 label |
| `--impl POLICY` | `both`; policies listed below |
| `--runs N` | 5 timed runs, plus one discarded warm-up |
| `--inbox K` | 10 |
| `--team NAME` | `team6` |
| `--output PATH` | `results/results.csv` (`results/m1.csv` with `--m1`, `results/m5.csv` with `--m5`) |
| `--m1` | M1: one untimed replay recording average and maximum comparisons/visits per command type and structure (needs counters ON) |
| `--m5` | M5: bytes per stored element for each structure and its alternative, from `sizeof` (no input file needed) |
| `--help` | Print usage |

Benchmark policies:

| Policy | Subscriber list | Topic index | Price index |
| --- | --- | --- | --- |
| `main` | DList | TopicTrie | AvlTree |
| `stl` | std::list wrapper | Full-path hash-map wrapper | std::map wrapper |
| `stl_list` | std::list wrapper | TopicTrie | AvlTree |
| `stl_topics` | DList | Full-path hash-map wrapper | AvlTree |
| `stl_price` | DList | TopicTrie | std::map wrapper |
| `both` | Runs `main` and `stl` | | |
| `all` | Runs all five individual policies | | |

Use hybrid policies for M3 so that each comparison changes one structure. These are whole-service timings; a hybrid run does not measure an isolated container operation.

```sh
./build/bench bench/workloads/w1_100k.txt \
    --workload W1 --impl all --runs 5 --output results/m3_replay.csv
```

Each run creates a fresh service in quiet mode. File reading, filtering and **parsing** happen before the clock starts: every line is parsed into a `Command` first, and the timed loop only calls `execute(command)`. Timing uses the kit's `steady_clock` median of five runs, and nothing is printed during timing.

M1 and M5 come from the same program:

```sh
./build/bench bench/workloads/w1_100k.txt --workload W1 --impl both --m1   # appends to results/m1.csv
./build/bench --m5                                                         # appends to results/m5.csv
```

## Automated checks and benchmarks

`bench/run_all.sh` runs everything in two phases:

1. **Checks:** Release build, `./build/tests`, the sample diff for `--impl=main` and `--impl=stl`, every `tests/scripts` file and `demo/demo.txt` with both implementations, the `--quiet` check, then the AddressSanitizer build and the logs in `logs/`. It stops at the first failure.
2. **Benchmarks:** seeded workloads, main vs stl, with one counters-ON build (operation counts and M1) and one counters-OFF build (timings), plus M5.

```sh
bash bench/run_all.sh --checks-only        # correctness checks and ASan logs only (about 1 minute)
bash bench/run_all.sh --smoke              # checks, then a tiny benchmark run (N=100)
LARGE_RUNS=5 PUBLISH=1 bash bench/run_all.sh   # the full run used for the submitted results
bash bench/run_all.sh --help               # every option
```

Defaults: W1, W2, W3 and W4 at N = 1,000 / 10,000 / 100,000 subscriptions, plus W1 and W3 at N = 1,000,000; seed 42; events = max(1,000, N/10), capped at 10,000 (`EVENTS_CAP`); five timed runs per measurement (`RUNS`, and `LARGE_RUNS` for N = 1,000,000). W2 is not run at 1,000,000 because half of all users follow one topic and the alerts it generates need tens of GB of memory. **W4** is the price-index worst case: N thresholds on one item inserted in sorted order, then the price falling through them.

Each invocation writes a new directory under `results/runs/`:

| Output | Meaning |
| --- | --- |
| `results.csv` | Replay timings and per-structure counters, counters enabled |
| `timings.csv` | Replay timings with counters compiled out |
| `m1.csv` | M1 average and maximum comparisons/visits per command type |
| `m5.csv` | M5 bytes per stored element |
| `manifest.csv` | Workload, subscriptions, events, seed, replay-command count, input path, checksum |
| `metadata.txt` | Machine, compiler, settings and source checksums |
| `status.txt` | `RUNNING`, `COMPLETE`, or failure status |

`PUBLISH=1` copies the finished CSVs to `results/`; without it, `results/results.csv` is never overwritten. In the kit CSV, **`n` counts replayed commands, not subscriptions**; `extra` records `input_subscriptions` and `input_events`, which the M2 plots use for N. Generated inputs stay under `bench/workloads/<run-id>/` (ignored by Git; regenerate them from the seed).

One-structure swaps for M3 (`stl_list`, `stl_topics`, `stl_price`) are run directly with `./build-bench-on/bench <input> --impl <policy>` and appended to the same CSV; see the M3 and M4 sections below.

## Generate M2 and M3 plots

Install matplotlib in your Python environment, then run:

```sh
python3 -m venv ~/.venvs/csen79-plots          # macOS blocks pip installs into the system Python
~/.venvs/csen79-plots/bin/python -m pip install matplotlib
~/.venvs/csen79-plots/bin/python results/plot.py --csv results/results.csv --out results/plots --m3-n 100000
```

The script writes:

- `results/plots/M2_W1.png`, `M2_W2.png`, and `M2_W3.png`: log-log scaling of time per command and recorded operation counts.
- `results/plots/M3_alternative_comparison.png`: all-custom versus the relevant one-structure STL replacement.

M3 needs `main` plus `stl_list` on W2, `stl_topics` on W1, and `stl_price` on W3. The script selects a size near `--m3-n`; check the size printed on each panel. If required hybrid rows are missing, it skips M3 and prints a message. M2 filters out older uninstrumented STL rows and requires paired five-run measurements.

M3 bars show time per replayed command (the CSV's `ns_per_op`).

## M4: adversarial workloads

Generate the deterministic stress cases:

```sh
python3 bench/gen_m4.py --out-dir bench/workloads/m4
```

| Input file | Default case |
| --- | --- |
| `m4_list.txt` | 100,000 users on one topic, then 10 publications |
| `m4_topic.txt` | 10,000 sibling topics, then 1,000 publications to the first-created child |
| `m4_price.txt` | 100,000 thresholds in sorted key order, then two price updates |

Compare the all-custom baseline with the relevant hybrid:

```sh
for impl in main stl_list; do
    ./build/bench bench/workloads/m4/m4_list.txt \
        --workload M4_LIST --impl "$impl" --runs 5 --output results/m4_replay.csv
done
for impl in main stl_topics; do
    ./build/bench bench/workloads/m4/m4_topic.txt \
        --workload M4_TOPIC --impl "$impl" --runs 5 --output results/m4_replay.csv
done
for impl in main stl_price; do
    ./build/bench bench/workloads/m4/m4_price.txt \
        --workload M4_PRICE --impl "$impl" --runs 5 --output results/m4_replay.csv
done
```

`python3 bench/gen_m4.py --help` lists size overrides. Record all overrides. Sorted inputs exercise AVL balancing, but this implementation currently compares AVL with std::map, not a plain BST.

## M5: memory

**Bytes per stored element** (what the handout asks for) come from `./build/bench --m5`, which writes `results/m5.csv`. It uses `sizeof` of the real hand-built nodes (`node_bytes()` in each header) and of the standard library's node layouts, plus the extra heap block each element needs (for example the AVL node's one-element vector, or the hash map's bucket pointer).

### Supplementary process-memory measurements

`results/memory.csv` contains sampled Windows peak working sets for the M4 workloads. This includes loaded input, shared service state, and allocator/runtime overhead. It is not an isolated container-memory measurement or a bytes-per-element estimate.

To reproduce on Windows, first build the current project with your GCC/MSYS2 toolchain into `build-gcc` in Release mode, with sanitizers off and counters on. Then run from the project root:

```powershell
python bench/gen_m4.py --out-dir build-gcc
powershell -ExecutionPolicy Bypass -File bench/measure_memory.ps1 -BuildDirectory build-gcc -OutputCsv results/memory.csv
```

The script expects `build-gcc/bench.exe`, samples working set every 5 ms, and passes `--runs 1`. It assumes the generator's default sizes and overwrites the output memory CSV. It includes an MSYS2 runtime-path adjustment when `C:\msys64\ucrt64\bin` exists. This Windows-specific script does not run natively on macOS/Linux. Supplement these process-memory observations with per-element storage estimates for M5.

## Reproduce M4 stress timings

Generate the deterministic workloads and run the all-custom baseline against one STL swap for each case:

```sh
mkdir -p results
python3 bench/gen_m4.py --out-dir bench/workloads/m4
for target in list topic price; do
    case "$target" in
        list)  label=M4_LIST;  policy=stl_list ;;
        topic) label=M4_TOPIC; policy=stl_topics ;;
        price) label=M4_PRICE; policy=stl_price ;;
    esac
    for impl in main "$policy"; do
        ./build/bench "bench/workloads/m4/m4_${target}.txt" \
            --workload "$label" --impl "$impl" --runs 5 \
            --output results/m4.csv
    done
done
```

Defaults are 100,000 hot-topic subscribers with 10 publications, 10,000 sibling topics with 1,000 publications, and 100,000 sorted price keys followed by two price updates. `python3 bench/gen_m4.py --help` lists size overrides. The benchmark appends results; choose a fresh CSV filename when starting a new experiment. These commands generate timing evidence only; the Windows sampler above separately records process-memory observations.

## Current recorded results

The following is a summary of data committed at revision `56abe08`, not a new benchmark run. The timing CSV contains 27 five-run measurements covering W1-W3 and M4 cases, all marked `Release -O2 sanitize=OFF counters=ON`. It includes main/STL and selected hybrid policies. Seeds, machine details, and command provenance should accompany the final data; the existing timing CSV does not contain a seed or full machine specification per row.

M2 results currently extend through 100,000 subscriptions. The DDR records a memory-limited attempt at 1,000,000; that required point remains pending. New automated runs create their own manifests and machine metadata.

### M3: one structure replaced

At 100,000 subscriptions and 10,000 event commands, each replay contains 110,000 commands. Values below come from `results/results.csv`. The ratio is **hybrid runtime / all-custom runtime**; below 1 means the STL replacement took less time.

| Comparison | Workload | Main ns/command | Hybrid ns/command | Hybrid / main |
| --- | --- | ---: | ---: | ---: |
| DList / std::list | W2 | 340,710.0 | 266,188.0 | 0.781 |
| TopicTrie / hash map | W1 | 50,809.1 | 48,581.5 | 0.956 |
| AvlTree / std::map | W3 | 59,028.0 | 59,374.8 | 1.006 |

These whole-service measurements do not directly establish isolated container speedups. Do not compare timing rows from different machines or build configurations as if the conditions were identical. Small differences, particularly the price-index result, need caution when drawing conclusions.

### Sampled peak process memory

Values below come from `results/memory.csv` and are whole-process MiB, not bytes per element.

| M4 case | Main MiB | Hybrid MiB | Hybrid policy |
| --- | ---: | ---: | --- |
| M4_LIST | 266.91 | 265.96 | `stl_list` |
| M4_TOPIC | 19.98 | 19.57 | `stl_topics` |
| M4_PRICE | 142.05 | 138.69 | `stl_price` |

See `docs/DDR.md` for the full M4 measurements and the explanations behind each workload.

## STATS and remaining evidence

`STATS` reports time, subscriptions, users, publications, and counters for `sub_list`, `topics`, and `price_index`. It reports comparisons, visits, allocations, moves, and any instrumented extras. STL comparator/hash instrumentation is now present, but counters still do not capture every nested-container allocation or equivalent internal movement. Use definitions from the DDR when comparing them.

Remaining evidence and submission work:

- Add M1 average and maximum counter changes per command type. The current M1 DDR table contains per-replay totals instead.
- Move parsing outside the timed replay before claiming the required parsing-free timings. Regenerate timing-dependent evidence after that change.
- Complete the 1,000,000-subscription measurements, or clearly document the resource limitation if the attempt fails.
- Correct the M3 per-command plot denominator and regenerate the image.
- Supplement process memory with M5 bytes-per-stored-element estimates.
- Finish each structure's DDR verdict and identify its owner, complete contribution statements, record team roles and dates, and prepare the final demo command file.
- Rerun final tests and sanitizer checks after code changes, and validate on SCU ECC.

## Demo

```sh
./build/app demo/demo.txt                 # price drop alerts exactly ana and fay (not ben), then TICK fires dev's and cruz's held alerts
./build/app --impl=stl demo/demo.txt      # the swap: identical output with the STL structures
./build/app demo/demo.txt | grep -v '^STATS' | diff - demo/demo.expected.txt
```

Live swap on a workload (shows STATS changing between implementations): `bash demo/live_swap.sh`.

## Machine used for the submitted results

Apple M4 (10-core), 24 GB RAM, macOS 15.7.4, Apple clang 17.0.0 (arm64), CMake 4.2.1, Release `-O2`, sanitizers off. Each run directory's `metadata.txt` records the exact details. The supplementary process-memory data in `results/memory.csv` came from a Windows machine with GCC (MSYS2).

## Assumptions where the spec is silent

- HISTORY records SUB options exactly as typed (`below 600` stays `600`).
- `INBOX`/`HISTORY` `n` must be a positive integer, otherwise `ERROR bad command`.
- `TICK 0` is valid and just prints the time.
- Topics with empty segments (`a//b`, a leading or trailing `/`) are `ERROR bad command`.
- Where the handout PDF and `docs/OUTPUT_FORMAT.md` disagree (clock starts at `D0 00:00`; a second SUB to the same topic is an error, not a replace; price subscriptions stay active and re-arm), we follow `OUTPUT_FORMAT.md` and the sample, as the cheatsheet directs.

## Repository layout

| Path | Contents |
| --- | --- |
| `src/main.cpp` | App flags and input loop |
| `include/team6/` | Service, parser, custom structures, implementation policies, and STL wrappers |
| `include/kit/` | Provided counters, timing, and CSV helpers |
| `tests/` | Doctest tests and command-script checks |
| `demo/` | Demo command file, its expected output, and the live-swap script |
| `samples/` | Starter scripts and expected Project 2 output |
| `tools/` | Seeded workload generators |
| `bench/` | Replay benchmark, automation, M4 generator, and Windows memory sampler |
| `results/` | Timing CSV, memory CSV, plots, experiment directories, and plotting code |
| `logs/` | Sanitizer evidence |
| `docs/DDR.md` | Requirements, candidates, predictions, measurements, and verdicts |
| `docs/team_contributions.md` | Contribution statements to complete for each team member |

Keep predictions recorded before measurements and preserve the original predictions when writing the final verdicts. Update this README and the stored evidence after the remaining work above is complete.
