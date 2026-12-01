Patrick:
My contributions focused on the application, testing, and the final benchmarks. I wrote the parser, main.cpp, the STL wrappers and the --impl policies, and converted the alert service into the final AlertService.h template with the RingBuffer inbox. I owned the doubly linked list's design decision and its use in the app, where the node handle saved at subscription makes unsubscribing O(1). I added the app test scripts, RingBuffer tests, demo scripts and sanitizer checks, and for the benchmarks moved parsing out of the timed section, added the M1 and M5 measurements, the W4 worst case and 1M runs, and re-ran the full set. I also drafted DDR and README sections.

Dante:
My contributions focused on implementing the custom topic trie and measuring the data structures. I owned the trie’s topic nodes and subscriber payloads, then added the path-creation and prefix-traversal operations used by the alert service. I also extended the benchmark work: collecting results, adding stress workloads and memory measurements, generating plots, and updating the DDR. I also helped work on linking the data structures to AlertService.h.

Shrey:
My contributions focused on implementing the custom AVL tree and supporting the application and benchmark workflow. I owned the tree’s insertion, removal, balancing rotations, and ordered range-query operations for price-threshold subscriptions. I also helped connect the data structures to AlertService.h, converted the structure tests to use the shared doctest runner, and checked the sanitizer build. I contributed benchmark automation through run_all.sh, updated the README with build, testing, and measurement instructions, and helped prepare the presentation and data-structure predictions. 

Schedule:
11/17: Project picked, starter kit
11/27: Repo layout and parser
11/28: Structures, unit tests, --impl flag
11/29: DDR template and first predictions
11/30: AlertService wired into the command loop
11/30: Benchmarks M1 to M5, DDRs finished