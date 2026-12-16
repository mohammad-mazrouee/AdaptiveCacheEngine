# Adaptive Cache Engine

A terminal cache simulator written in C++17. The cache supports FIFO and LRU replacement, manual mode switching, clearing, and an Adaptive mode that picks the better of FIFO and LRU automatically using two shadow caches. It can also generate workloads, replay them, and compare FIFO, LRU and Adaptive on the same workload.

## Files

- `Cache.h`, `Cache.cpp` - the cache (manual doubly linked list + `std::unordered_map` from the standard library as the hash table) and the adaptive logic
- `Workload.h` - workload generators, seed, replay, comparison and their commands (header only)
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

The test program prints PASS or FAIL for each check and returns exit code 0 only if all checks pass. The current version runs 281 checks, and all of them pass.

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
| `REPLAY` | Run the last generated workload on the cache. |
| `COMPARE` | Run the last generated workload on temporary FIFO, LRU and Adaptive caches and print a report. The main cache is not changed. |
| `EXIT` | Quit. |

Commands are not case sensitive. Keys cannot contain spaces.

`GENERATE` and `EXPORT` are reserved names. They are not implemented and only print that they are not available.

## Workloads

A workload is an ordered list of requests (operation `GET`, `PUT` or `REMOVE`, key, and value if needed) kept in memory. The three generators create `GET` requests only. Only the last generated workload is stored. An invalid `WORKLOAD` command leaves it unchanged.

| Type | Keys | Simulates |
|---|---|---|
| `HOTSET count hotSize` | random choice from `HOT_1` ... `HOT_hotSize` | a small group of popular records |
| `SCAN count` | `SCAN_1`, `SCAN_2`, ... `SCAN_count`, each once | reading many different records in order |
| `CHANGING count phaseLength hotSize` | `GROUP_A_*` for one phase, then `GROUP_B_*`, and so on | popular data that changes over time |

All numbers must be positive integers up to 2147483647. `count` can be at most 1000000. The last phase of `CHANGING` may be shorter than `phaseLength`.

After generation the program prints the type, request count, parameters, seed and the first 10 requests. `WORKLOAD` does not need a cache.

Examples (each line is a separate command):

    WORKLOAD HOTSET 1000 15
    WORKLOAD SCAN 1000
    WORKLOAD CHANGING 1000 100 15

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
- `WORKLOAD` supports the three types above and `count` up to 1000000.
- The window size and evaluation interval are compile-time constants, not commands.
- Hit rates are rounded to two decimals, so a result with very few misses (for example 999950 hits and 50 misses) is printed as `100.00%`.
- `COMPARE` always starts its Adaptive run from FIFO, even if the main cache started Adaptive mode from LRU.
- `COMPARE` uses the stored workload only; there is no option to choose another capacity or workload.
- The shadow caches always insert a key after a miss (as `REPLAY` does), but a `GET` typed by the user does not insert anything into the main cache. In interactive use the shadows therefore model a slightly different behavior from the main cache.
- Adaptive evaluation replays 100 requests into two small caches every 25 GETs, which is fine for this project size but is not optimized.

## Not implemented

LFU, more workload types (for example Zipf), saving workloads to files, CSV export, charts, GUI.
