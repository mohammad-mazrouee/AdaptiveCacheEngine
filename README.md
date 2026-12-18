# Adaptive Cache Engine

A terminal cache simulator written in C++17. The cache supports FIFO and LRU replacement, manual mode switching, clearing, and an Adaptive mode that picks the better of FIFO and LRU automatically using two shadow caches. It can also generate workloads (including a Zipf workload with skewed popularity), replay them, compare FIFO, LRU and Adaptive on the same workload, run the comparison at many cache capacities, export the results to a CSV file and draw SVG charts from them.

## Files

- `Cache.h`, `Cache.cpp` - the cache (manual doubly linked list + `std::unordered_map` from the standard library as the hash table) and the adaptive logic
- `Workload.h` - workload generators (HOTSET, SCAN, CHANGING, ZIPF), seed, replay, comparison, the experiment history and their commands (header only)
- `Report.h` - `SWEEP`, `EXPORT` (CSV) and `CHARTS` (SVG) (header only)
- `main.cpp` - command line interface
- `tests.cpp` - automated tests (no manual input needed)
- `README.md` - this file: how to build, run and use the program
- `REPORT.md` - technical report: data structures, complexity, experiments, testing, limitations
- `PRESENTATION.md` - short presentation outline, oral-defense questions with answers, code walkthrough and a demonstration plan

## Requirements

- A C++17 compiler. The project was built and tested with g++ 13.3.0 (Ubuntu 24.04).
- No external libraries. Only the C++ standard library is used.

## Build and run

    g++ -std=c++17 -Wall -Wextra -pedantic main.cpp Cache.cpp -o cache
    ./cache

## Build and run the tests

    g++ -std=c++17 -Wall -Wextra -pedantic tests.cpp Cache.cpp -o tests
    ./tests

The test program prints PASS or FAIL for each check and returns exit code 0 only if all checks pass. The current version runs 386 checks, and all of them pass. The tests create a few temporary files and folders (`tmp_test_*`) in the current directory and delete them again.

## Commands

| Command | Description |
|---|---|
| `CREATE capacity [FIFO\|LRU\|ADAPTIVE]` | New empty cache. Resets entries, statistics and all adaptive state. Capacity must be a positive integer up to 2147483647. Default mode is FIFO. |
| `PUT key value` | Insert or update. The value may contain spaces. |
| `GET key` | Print the value (hit) or report a miss. |
| `REMOVE key` | Delete a key if it exists. |
| `MODE FIFO\|LRU\|ADAPTIVE` | Select the replacement mode. Entries and main statistics are kept. |
| `CLEAR` | Remove all entries and reset hits, misses and evictions. Capacity and mode are kept. In Adaptive mode the rolling window and shadow caches are cleared too. |
| `DISPLAY` | FIFO: oldest to newest. LRU: most recently used to least recently used. |
| `STATS` | Main cache statistics, plus adaptive tracking in Adaptive mode. |
| `SEED value` | Set the random seed (integer). Default seed is 42. |
| `WORKLOAD HOTSET count hotSize` | Generate GETs on a limited set of hot keys. |
| `WORKLOAD SCAN count` | Generate GETs on keys that never repeat. |
| `WORKLOAD CHANGING count phaseLength hotSize` | Generate GETs on a hot set that changes every phase. |
| `WORKLOAD ZIPF N count s` | Generate GETs where popular keys are requested more often (Zipf distribution). |
| `REPLAY` | Run the last generated workload on the cache. |
| `COMPARE` | Run the last generated workload on temporary FIFO, LRU and Adaptive caches and print a report. The main cache is not changed. The result is added to the experiment history. |
| `SWEEP minCapacity maxCapacity step` | Run the last generated workload on temporary FIFO, LRU and Adaptive caches at every capacity from min to max. The main cache is not changed. The results are added to the experiment history. |
| `EXPORT filename.csv` | Save the experiment history as a CSV file. |
| `CHARTS` | Draw SVG charts from the experiment history into the folder `cache_charts`. |
| `EXIT` | Quit. |

Commands are not case sensitive. Keys cannot contain spaces.

`GENERATE` is a reserved name. It is not implemented and only prints that it is not available.

## Workloads

A workload is an ordered list of requests (operation `GET`, `PUT` or `REMOVE`, key, and value if needed) kept in memory. The four generators create `GET` requests only. Only the last generated workload is stored. An invalid `WORKLOAD` command leaves it unchanged.

| Type | Keys | Simulates |
|---|---|---|
| `HOTSET count hotSize` | random choice from `HOT_1` ... `HOT_hotSize` | a small group of popular records |
| `SCAN count` | `SCAN_1`, `SCAN_2`, ... `SCAN_count`, each once | reading many different records in order |
| `CHANGING count phaseLength hotSize` | `GROUP_A_*` for one phase, then `GROUP_B_*`, and so on | popular data that changes over time |
| `ZIPF N count s` | `ZIPF_1` ... `ZIPF_N`, popular ranks chosen more often (see below) | a few very popular records and a long tail of rare ones |

For `HOTSET`, `SCAN` and `CHANGING`, all numbers must be positive integers up to 2147483647. `count` can be at most 1000000. `ZIPF` has its own limits, described in the next section. The last phase of `CHANGING` may be shorter than `phaseLength`.

After generation the program prints the type, request count, parameters, seed and the first 10 requests. `WORKLOAD` does not need a cache.

Examples (each line is a separate command):

    WORKLOAD HOTSET 1000 15
    WORKLOAD SCAN 1000
    WORKLOAD CHANGING 1000 100 15
    WORKLOAD ZIPF 100 10000 1.2

## Zipf workload

`WORKLOAD ZIPF N count s` generates `count` GET requests on the keys `ZIPF_1` to `ZIPF_N`. Key `ZIPF_1` has rank 1 (the most popular) and `ZIPF_N` has rank N (the least popular).

- `N` - number of distinct keys (positive integer, at most 1000000).
- `count` - number of GET requests (positive integer, at most 1000000).
- `s` - concentration parameter (decimal number from 0 to 10).
- The seed comes from the existing `SEED` command.

The probability of choosing rank i is

    P(i) = (1 / i^s) / ( 1/1^s + 1/2^s + ... + 1/N^s )

The denominator is the sum over all ranks, so the probabilities add up to 1.

- **s = 0.** Every `1 / i^0` equals 1, so every rank has probability 1/N. All keys are equally likely (uniform selection).
- **Larger s.** The weight `1 / i^s` falls faster with the rank, so rank 1 takes a bigger share and the tail gets a smaller one. For N = 100 the theoretical probability of rank 1 is 1.00% at s = 0, 19.28% at s = 1 and 61.16% at s = 2.
- **Large N and s.** At large s the rarest keys have such a small probability that they may not appear at all in a short workload. This is normal.

How a request is chosen: the program computes all N probabilities, builds the running totals (cumulative probabilities), draws one random number between 0 and 1 from the existing `std::mt19937` engine, and picks the first rank whose running total is above that number (binary search). The engine is restarted from the seed for every generated workload, so the same N, count, s and seed always give the same sequence.

Invalid input is rejected and the stored workload is kept: missing or extra arguments, N or count that are zero, negative, not integers or above 1000000, and s that is negative, not a plain decimal number (for example `abc`, `nan`, `inf`, `1e3`) or above 10.

The command prints the type, parameters, seed, request count, the share of requests that went to `ZIPF_1`, and the first 10 requests. Example:

    cache> SEED 42
    Active seed: 42
    cache> WORKLOAD ZIPF 100 10000 1.2
    Workload generated: ZIPF
    Requests:   10000
    Parameters: N=100, count=10000, s=1.2
    Seed:       42
    Rank 1 key: ZIPF_1 is 27.82% of the requests
    First 10:
      1. GET ZIPF_2
      2. GET ZIPF_21
      3. GET ZIPF_66
      4. GET ZIPF_1
      5. GET ZIPF_14
      6. GET ZIPF_19
      7. GET ZIPF_7
      8. GET ZIPF_6
      9. GET ZIPF_1
      10. GET ZIPF_3

The workload is stored like the other types, so `REPLAY`, `COMPARE` and `SWEEP` use it. Every request goes through the normal cache GET logic (a miss inserts the key, as in `REPLAY`), so Adaptive tracking works as for the other workloads.

## Experiment history, CSV export, sweep and charts

### Experiment history

The program keeps a list of experiment results for the current session. Every `COMPARE` adds one experiment (three rows: FIFO, LRU, ADAPTIVE). Every capacity of a `SWEEP` adds one experiment too. The results are the numbers measured by the real cache objects; nothing is typed in or estimated. The history is lost when the program exits (use `EXPORT` first). It holds at most 5000 rows; when it is full, `COMPARE` still prints its report but says it was not saved, and `SWEEP` is rejected.

`COMPARE` and `SWEEP` run on temporary caches that start empty (the Adaptive one starts in FIFO). The main cache, its entries, statistics, mode and Adaptive state are not touched.

### SWEEP

    SWEEP minCapacity maxCapacity step

Runs the stored workload at the capacities `minCapacity`, `minCapacity + step`, `minCapacity + 2*step`, ... up to `maxCapacity`. For each capacity a new FIFO cache, a new LRU cache and a new Adaptive cache (starting in FIFO, W = 100, E = 25) are created empty and receive exactly the same request sequence. This is the same procedure as `COMPARE`. A table with the hit rate of each policy and the number of Adaptive switches is printed.

Limits: all three numbers must be positive integers, `minCapacity` must not be larger than `maxCapacity`, `maxCapacity` can be at most 1000000, and at most 50 capacities are allowed. A workload must exist, but no cache is needed. Example:

    cache> SWEEP 5 50 5
    CAPACITY SWEEP
    Workload: ZIPF (N=100, count=10000, s=1.2, seed=42)
    Requests: 10000
    Capacities: 10 (5 to 50, step 5)

    Capacity  FIFO        LRU         ADAPTIVE    Switches
    5         33.65%      37.94%      37.82%      9
    10        48.18%      54.55%      54.46%      1
    ...

### EXPORT

    EXPORT filename.csv

Writes all experiment rows recorded so far to the file. The name must end in `.csv` and contain no spaces; it can include a folder path (the folder must exist). An existing file with the same name is overwritten. The history is kept, so you can run more experiments and export again; each export contains everything recorded in the session. `EXPORT` is rejected if there are no results yet, if the name is invalid, or if the file cannot be created or written (the message says so and the program continues).

The file has a header row and one row per algorithm per experiment. Fields that contain a comma are put in double quotes. Lines end with `\n`.

| Column | Meaning |
|---|---|
| `algorithm` | FIFO, LRU or ADAPTIVE |
| `capacity` | cache capacity of the run |
| `requests` | number of requests executed (all operations in the workload) |
| `hits` | GET requests found in the cache |
| `misses` | GET requests not found |
| `hit_rate_percent` | hits / (hits + misses) * 100, two decimals; empty if the workload has no GET |
| `miss_rate_percent` | misses / (hits + misses) * 100, two decimals; empty if the workload has no GET |
| `evictions` | entries removed because the cache was full |
| `policy_switches` | Adaptive policy switches; always 0 for FIFO and LRU |
| `experiment_id` | number of the experiment; the three rows of one run share it |
| `source` | COMPARE or SWEEP |
| `workload` | HOTSET, SCAN, CHANGING or ZIPF |
| `parameters` | workload parameters |
| `seed` | seed used for the workload (SCAN ignores it) |

The first nine columns are the required ones. The last five say where a row came from. Example (from the session in `REPORT.md`):

    algorithm,capacity,requests,hits,misses,hit_rate_percent,miss_rate_percent,evictions,policy_switches,experiment_id,source,workload,parameters,seed
    FIFO,10,10000,4818,5182,48.18,51.82,5172,0,1,COMPARE,ZIPF,"N=100, count=10000, s=1.2",42
    LRU,10,10000,5455,4545,54.55,45.45,4535,0,1,COMPARE,ZIPF,"N=100, count=10000, s=1.2",42
    ADAPTIVE,10,10000,5446,4554,54.46,45.54,4544,1,1,COMPARE,ZIPF,"N=100, count=10000, s=1.2",42

### CHARTS

    CHARTS

Creates SVG files in the folder `cache_charts` (created if needed, existing files with the same names are overwritten). SVG is a text format, so the program writes the files directly; open them in any web browser. The program builds the SVG text itself (rectangles, lines, circles and text) from the recorded results and scales the bars and points to the values. No library is used.

| File | Chart | Data used | Needs |
|---|---|---|---|
| `chart1_policy_hit_rates.svg` | Bars: hit rate of FIFO, LRU, Adaptive | the latest experiment | 1 experiment |
| `chart2_hit_rate_vs_capacity.svg` | Lines: hit rate against capacity | the most recent workload (type, parameters and seed) that has results for at least 2 capacities; if a capacity was run several times, the latest run | 2 capacities, same workload (use `SWEEP`) |
| `chart3_adaptive_switches.svg` | Bars: Adaptive policy switches | Adaptive rows, the latest 12 | 1 Adaptive result |
| `chart4_workload_types.svg` | Grouped bars: hit rate per workload type | the capacity that has results for the most workload types (ties: the most recent), latest experiment of each type at that capacity | 2 workload types at the same capacity |

Every chart has a title, axis labels, a legend and the value printed on each bar (hover text on line points). Charts 1, 2 and 4 use a hit-rate axis from 0 to 100. If the data is not enough for a chart, the program prints `Skipped ...` with the reason and does not draw it. Experiments with no GET requests are not drawn as hit rates.

A typical workflow:

    SEED 42
    WORKLOAD ZIPF 100 10000 1.2
    CREATE 10
    COMPARE
    SWEEP 5 50 5
    WORKLOAD HOTSET 1000 15
    COMPARE
    EXPORT results.csv
    CHARTS

## Seed and reproducibility

`SEED` sets the seed of one `std::mt19937` engine. The engine is restarted from this seed at the start of every generation, so the same seed and parameters always give the same sequence, no matter what was generated before. A key number is `engine() % hotSize + 1`. `std::uniform_int_distribution` is not used because its output can differ between compilers.

The default seed is 42. `SEED` does not change a workload that is already stored. `SCAN` is not random, so the seed does not affect it.

## Replay

`REPLAY` needs a cache and a stored workload. It does not generate anything.

1. The main cache is cleared like `CLEAR`. Capacity and mode are kept.
2. In Adaptive mode the active policy goes back to the starting policy, which is the policy that was active when Adaptive mode was turned on. `CLEAR` alone does not do this. Without this step a second replay could start with a different policy and give different results.
3. The requests run in their stored order.
4. A summary shows the request count and main cache statistics. In Adaptive mode it also shows evaluations and the policy switches made during this replay. The switch counter in `STATS` keeps adding up, as it does after `CLEAR`.

Example:

    CREATE 5 ADAPTIVE
    SEED 7
    WORKLOAD CHANGING 500 100 6
    REPLAY

Output of `REPLAY` (the numbers come from the actual run):

    Replaying CHANGING (count=500, phaseLength=100, hotSize=6, seed=7)...
    Replay complete.
    Requests executed: 500
    Hits:        400
    Misses:      100
    Hit rate:    80.00%
    Evictions:   95
    Entries:     5 / 5
    Mode:        ADAPTIVE (final policy FIFO)
    Evaluations: 17
    Switches:    2 (this replay)

### Why a GET miss inserts the key

The workloads contain only GETs. If a miss did not load the key, the cache would stay empty and every request would miss. So during replay a miss is treated like cache-aside: the record is fetched from imaginary backing storage and stored with `PUT key data_key`. A normal `GET` typed by the user still does not insert anything.

### Replay and Adaptive mode

Every replayed GET goes through `Cache::get`, so it enters the rolling window and evaluations happen at GET 100, 125, 150 and so on. The PUT after a miss is not recorded in the window. Replay has no adaptive logic of its own.

## Reports

The program does not write any report file. `COMPARE` prints its report in the terminal only, and `REPLAY` and `STATS` print their summaries the same way. The written project report is the separate file `REPORT.md`. It contains experiments that were produced with the commands in this README, using fixed seeds, so they can be repeated.

## Compare

Syntax: `COMPARE` (no arguments).

Prerequisites: a cache created with `CREATE` and a workload generated with `WORKLOAD`. Extra arguments, a missing cache or a missing workload are rejected with a message and nothing is run.

### How the comparison is fair

`COMPARE` reads only one thing from your main cache: its capacity. It then builds three new temporary caches:

| Run | Policy | Initial state |
|---|---|---|
| FIFO | FIFO | empty, zero statistics, main cache capacity |
| LRU | LRU | empty, zero statistics, main cache capacity |
| ADAPTIVE | Adaptive, starting policy FIFO | empty, zero statistics, empty window, zero switches, main cache capacity |

The same stored request list is run on all three, in the same order. The workload is not generated again. Each run uses the same rules as `REPLAY`: a GET goes through the cache's normal `get`, and on a miss the key is stored with `data_<key>` (cache-aside). That automatic store is not counted as a request. PUT and REMOVE requests run normally. The Adaptive run uses the normal Adaptive cache from `Cache.cpp`, so its rolling window, evaluations at GET 100, 125, 150 and so on, and policy switches work exactly as in Adaptive mode. `COMPARE` has no adaptive logic of its own.

Because the temporary caches are created from scratch every time, running `COMPARE` twice on the same workload prints identical reports.

### The report

| Item | Meaning |
|---|---|
| Workload, Requests, Capacity | the stored workload type, its request count, and the capacity used for all three runs |
| Hits | GET requests found in the cache |
| Misses | GET requests not found in the cache |
| Hit Rate | Hits / (Hits + Misses) * 100. Shown as `N/A` if the workload has no GET requests |
| Evictions | entries removed to make room for a new key |
| Evaluations (Adaptive) | how many times the Adaptive cache compared its two shadow caches |
| Policy switches (Adaptive) | how many times the Adaptive cache changed its active policy |
| Final policy (Adaptive) | the active policy when the workload ended |

### Your main cache is not changed

`COMPARE` only reads the capacity of the main cache. Its entries, hits, misses, evictions, mode, Adaptive window, evaluation schedule, active policy and switch counter stay exactly as they were. `CLEAR` is never called on it. The automated tests check this for FIFO, LRU and Adaptive main caches.

### Example

    CREATE 5
    SEED 7
    WORKLOAD CHANGING 500 100 6
    COMPARE

Output of `COMPARE` (the numbers come from the actual run):

    COMPARISON REPORT
    Workload: CHANGING (count=500, phaseLength=100, hotSize=6, seed=7)
    Requests: 500
    Capacity: 5

    Policy      Hits    Misses    Hit Rate    Evictions
    FIFO        404     96        80.80%      91
    LRU         384     116       76.80%      111
    ADAPTIVE    400     100       80.00%      95

    Adaptive details:
    Evaluations: 17
    Policy switches: 2
    Final policy: FIFO
    Your main cache was not changed.
    Saved as experiment #1 (1 recorded).

## Adaptive mode

Parameters (constants at the top of `Cache.h`):

- `WINDOW_SIZE = 100` - the rolling window holds the latest 100 GET requests
- `EVAL_INTERVAL = 25` - evaluation every 25 new GET requests after the first one

How it works:

1. Every GET sent to the main cache is recorded in the rolling window, whether it is a hit or a miss. PUT and REMOVE are not recorded. When the window is full, the oldest request is dropped and the new one is appended, so the order is always kept.
2. The first evaluation happens at GET number 100, the next at 125, then 150, and so on. Each evaluation uses only the latest 100 GET requests.
3. At an evaluation both shadow caches (FIFO and LRU, each with the same capacity as the main cache) are cleared, then the 100 requests are replayed into both in the same order. A key that is present is a hit. A missing key is a miss and is inserted, evicting by that shadow cache's own policy. A hit in the LRU shadow cache updates its recency order.
4. The policy with more shadow hits is selected. If the hit counts are equal, the current policy is kept.
5. If the selected policy differs from the active one, the main cache changes its policy and the policy-switch counter goes up by one. The main cache is never cleared or recreated, and its list order is kept (same rule as a manual `MODE` switch).

The GET that triggers an evaluation was itself handled with the policy that was active before the evaluation. The new policy applies from the next operation on. The CLI prints `Adaptive: policy switched to ...` when this happens.

Entering and leaving:

- `MODE ADAPTIVE` keeps the currently active FIFO or LRU policy as the starting policy and starts with an empty window and a fresh schedule. If Adaptive mode is already on, nothing changes.
- `MODE FIFO` or `MODE LRU` while Adaptive is on stops automatic switching, clears the window and shadow caches, and uses the chosen policy.
- `CREATE capacity ADAPTIVE` creates a new cache and turns Adaptive mode on right away.

Reset rules:

| | Window and schedule | Shadow caches and last results | Switch counter | Main statistics |
|---|---|---|---|---|
| `CREATE` | reset | reset | reset | reset |
| `CLEAR` | reset | cleared | kept | reset |
| `MODE ADAPTIVE` (from FIFO/LRU) | reset | cleared | kept | kept |
| `MODE FIFO/LRU` (from Adaptive) | cleared | cleared | kept | kept |

`CLEAR` keeps the switch counter, so the counter shows the switches made since the last `CREATE`. It also keeps the active policy and Adaptive mode.

### STATS in Adaptive mode

    Capacity:  3
    Entries:   3
    Hits:      50
    Misses:    50
    Hit rate:  50.00%
    Evictions: 0
    Mode:      ADAPTIVE
    Policy:    LRU (active)
    Adaptive tracking:
      Window filled:          100 / 100
      GETs until evaluation:  25
      Policy switches:        1
      Evaluations done:       1
      Last evaluation (shadow caches, last 100 GETs):
        FIFO shadow hits:     33 (33.00%)
        LRU shadow hits:      49 (49.00%)

Before the first evaluation the last line reads `Last evaluation: none yet`. The `Hits`, `Misses` and `Evictions` lines are main cache statistics only. Shadow cache numbers are kept separate and never added to them.

## Design notes

- The list uses two sentinel nodes (`head_` and `tail_`). The node right after `head_` is the newest (FIFO) or most recently used (LRU) entry. The node right before `tail_` is the one evicted.
- The hash table maps each key to its list node, so a lookup finds the node without walking the list. With a good hash function the lookup is O(1) on average. In the worst case (many keys in one bucket) it is O(capacity). Moving or unlinking a node is always O(1) once the node is known, because the list is doubly linked.
- `mode_` always holds the active policy (FIFO or LRU). A separate `adaptive_` flag says whether automatic selection is on.
- The two shadow caches are ordinary `Cache` objects created the first time Adaptive mode is turned on. They have their own list, hash table and counters, and never share anything with the main cache. They are never in Adaptive mode themselves.
- The rolling window is a `std::vector` of 100 keys used as a ring buffer.
- `Cache::isValid()` checks that the list and hash table agree, the size never exceeds capacity, the window is consistent, and the shadow caches are valid. The tests call it after operations.

## Limitations

- Keys cannot contain spaces.
- The workload is kept in memory only and is lost when the program exits.
- `WORKLOAD` supports the four types above, `count` up to 1000000 and, for ZIPF, N up to 1000000 and s from 0 to 10.
- The experiment history is kept in memory only (at most 5000 rows). Export it with `EXPORT` before leaving the program.
- `SWEEP` runs up to 50 capacities and can be slow for very large workloads (see `REPORT.md`).
- `CHARTS` always writes to the folder `cache_charts` in the current directory. Charts for which there is not enough data are skipped, and an old file with the same name from an earlier run is not removed.
- CSV lines end with `\n`, not `\r\n`.
- The window size and evaluation interval are compile-time constants, not commands.
- Hit rates are rounded to two decimals, so a result with very few misses (for example 999950 hits and 50 misses) is printed as `100.00%`.
- `COMPARE` always starts its Adaptive run from FIFO, even if the main cache started Adaptive mode from LRU.
- `COMPARE` uses the stored workload and the capacity of the main cache. Use `SWEEP` to test other capacities.
- The shadow caches always insert a key after a miss (as `REPLAY` does), but a `GET` typed by the user does not insert anything into the main cache. In interactive use the shadows therefore model a slightly different behavior from the main cache.
- Adaptive evaluation replays 100 requests into two small caches every 25 GETs, which is fine for this project size but is not optimized.

## Not implemented

LFU, saving workloads to files, a GUI.
