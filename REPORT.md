# Adaptive Cache Engine - Technical Report

This report describes the final version of the project. Every number in it was produced by the program or by the test suite during the final review. The report states clearly which results were measured, which are analysis of the code, and which are conceptual discussion.

Environment used for all measurements: g++ 13.3.0, Ubuntu 24.04, compiled with `-std=c++17 -Wall -Wextra -pedantic`.

## A. Project Overview

### Goal

The project is a terminal cache simulator. It stores key-value pairs in a cache of fixed capacity and removes an entry when the cache is full. It compares three ways of choosing the entry to remove (FIFO, LRU and an adaptive method that chooses between them), so that their behavior can be studied on the same requests.

### Main features

- A cache with a fixed capacity, built from a manually written doubly linked list and a hash table.
- Two replacement policies, FIFO and LRU, which can be switched at any time without losing entries.
- An Adaptive mode that watches recent GET requests and selects FIFO or LRU automatically.
- Statistics: hits, misses, hit rate, evictions, and, in Adaptive mode, evaluations and policy switches.
- Three deterministic workload generators (HOTSET, SCAN, CHANGING) with a settable seed.
- `REPLAY`, which runs the stored workload on the main cache.
- `COMPARE`, which runs the stored workload on three temporary caches (FIFO, LRU, Adaptive) and prints a report, without changing the main cache.
- An automated test program with 281 checks.

### Supported commands

| Command | Purpose |
|---|---|
| `CREATE capacity [FIFO\|LRU\|ADAPTIVE]` | create a new empty cache |
| `PUT key value` | insert or update |
| `GET key` | look up a key |
| `REMOVE key` | delete a key |
| `MODE FIFO\|LRU\|ADAPTIVE` | change the replacement mode |
| `CLEAR` | remove all entries and reset statistics |
| `DISPLAY` | show the entries in policy order |
| `STATS` | show statistics (and adaptive tracking) |
| `SEED value` | set the workload seed (default 42) |
| `WORKLOAD HOTSET count hotSize` | generate a hot-set workload |
| `WORKLOAD SCAN count` | generate a scan workload |
| `WORKLOAD CHANGING count phaseLength hotSize` | generate a changing hot-set workload |
| `REPLAY` | run the stored workload on the main cache |
| `COMPARE` | compare FIFO, LRU and Adaptive on the stored workload |
| `EXIT` | quit |

`GENERATE` and `EXPORT` are reserved names. They are not implemented and only print a "not available" message.

### Supported replacement policies

- **FIFO** (first in, first out): the entry that has been in the cache longest is removed.
- **LRU** (least recently used): the entry that was used least recently is removed.
- **ADAPTIVE**: automatically selects FIFO or LRU. It is a mode that chooses between the two policies, not a third replacement rule.

## B. Data Structures and Architecture

### Hash table

The hash table is `std::unordered_map<std::string, Node*>` from the C++ standard library. It maps each key to the list node that holds that key. Its role is fast lookup: given a key, the cache finds the node without walking the list. The hash table itself is not hand-written; only the doubly linked list is written manually.

### Doubly linked list

Nodes (`struct Node`) hold a key, a value, and `prev` and `next` pointers. The list has two sentinel nodes, `head_` and `tail_`, that never hold data. This removes special cases for empty lists and for the first and last real node. The node right after `head_` is the newest (FIFO) or most recently used (LRU) entry. The node right before `tail_` is always the one that gets evicted. The list supports O(1) removal of any node and O(1) insertion at the front, because a node knows both neighbors.

### How the two structures work together

Every entry exists exactly once in each structure. The hash table answers "is this key present, and where is its node?". The list keeps the order that the policy needs. This gives fast lookup and fast reordering together:

- Hit: the hash table finds the node. In LRU the node is unlinked and moved to the front; in FIFO nothing moves.
- Miss with a full cache: the node before `tail_` is unlinked, its key is erased from the hash table, and the node is deleted.
- New key: a node is created, put at the front, and added to the hash table.

`Cache::isValid()` checks that both structures agree (same nodes, same keys, size not above capacity, correct neighbors). The tests call it after operations.

### FIFO and LRU on the shared structures

The two policies use the same list and the same hash table. The only difference is whether an access moves the node to the front:

| Operation | FIFO | LRU |
|---|---|---|
| GET hit | no move | move to front |
| PUT of an existing key | update value, no move | update value, move to front |
| Eviction | remove node before `tail_` | remove node before `tail_` |

Because the structures are shared, switching mode is just changing `mode_`. The list is not rebuilt.

### Shadow caches and Adaptive mode

In Adaptive mode the main cache owns two extra `Cache` objects, a FIFO shadow and an LRU shadow, with the same capacity as the main cache. They are ordinary caches with their own list, hash table and counters, and they never share anything with the main cache. They never hold the real data. They are only used to answer the question: "if the recent requests had been served by pure FIFO, or by pure LRU, how many hits would there have been?". The main cache also keeps a ring buffer (`std::vector` of `W` keys) with the latest GET requests. The shadows are created the first time Adaptive mode is turned on.

## C. Time Complexity

Notation: `C` is the cache capacity, `n` is the number of requests in a workload, `W` is the window size (100), `E` is the evaluation interval (25), and `L` is the length of a key.

Hash table assumption: `std::unordered_map` gives average O(1) lookup, insert and erase only when the hash function spreads keys evenly and the load factor is kept bounded, which the standard library does by rehashing. In the worst case (many keys in the same bucket) each of these operations is O(size), and the size here never exceeds `C`. An insert that triggers a rehash costs O(size) once, but the average cost per insert stays O(1). Hashing and comparing a key costs O(L); keys in this project are short, so `L` is treated as a constant. The tables below give the average case under this assumption and the worst case without it.

| Operation | Average case | Worst case | Notes (from the code) |
|---|---|---|---|
| GET | O(1) | O(C) | one hash lookup, at most one unlink and relink; in Adaptive mode also adds the key to the window, which is O(1) plus the evaluation cost below |
| PUT | O(1) | O(C) | one lookup, possibly one eviction, one node creation, one hash insert |
| REMOVE | O(1) | O(C) | one lookup, unlink, hash erase, delete |
| Eviction | O(1) | O(C) | pointer changes are O(1); the hash erase is the part that can degrade |
| DISPLAY | O(C) | O(C) | `entries()` walks the whole list and copies each pair; printing is also O(C) |
| Adaptive evaluation (one) | O(C + W) | O(C + W*C) | clears both shadows (frees at most C nodes each), then replays at most `W` requests through each; each replayed request is a GET and maybe a PUT on a shadow, so it follows the GET and PUT rows |
| Workload generation | O(n) | O(n) | one random number and one string per request; SCAN needs no random numbers; the result uses O(n) memory |
| REPLAY | O(n + (n/E)*(C + W)) | O(n*C + (n/E)*W*C) | n requests on the main cache, plus about `(n-W)/E + 1` evaluations if the cache is Adaptive; for FIFO and LRU modes only the first term applies; the initial `CLEAR` adds O(C) |
| COMPARE | O(n + (n/E)*(C + W)) | O(n*C + (n/E)*W*C) | three independent runs, so about three times the cost of one replay (the FIFO and LRU runs are the O(n) term; the Adaptive run adds the evaluation term); the constant factor is about 3, the order is unchanged |

How the evaluation cost is accounted for: an evaluation happens at GET number 100 and then every 25 GETs. For `n` GETs there are `(n - 100)/25 + 1` evaluations when `n >= 100`. Each one replays up to `W` = 100 requests through two shadow caches, so on average the evaluation work per GET is about `2 * W / E` = 8 shadow operations. With the fixed constants this is a constant factor, so the whole Adaptive run is still linear in `n` on average. It is, however, clearly more expensive than plain FIFO or LRU.

Measured scale check (single runs, not a benchmark; wall time of one whole session including workload generation and all three policies): with `CREATE 100` and 1,000,000 requests, `COMPARE` finished in about 3.0 s (HOTSET 1000000 50), 5.6 s (SCAN 1000000) and 3.3 s (CHANGING 1000000 5000 20). Each of these runs performed 39,997 evaluations, which matches the formula above.

## D. FIFO vs LRU

FIFO decides only by arrival time: an entry that is used all the time is still removed once it becomes the oldest. LRU decides by the time of last use: an entry that keeps being used keeps moving to the front and stays. LRU therefore keeps "recently useful" data and FIFO keeps "recently loaded" data. Neither is better in every case. LRU needs an extra list move on every hit; FIFO does not.

The CLI workloads (HOTSET, SCAN, CHANGING) pick keys uniformly at random inside a group, or never repeat keys (SCAN). They have no skew, so they do not strongly separate the two policies (see section F). To show cases where the policies really differ, the following hand-built request sequences were run through the project's own `compareWorkload` function (the function used by `COMPARE`), using a small harness listed in Appendix A. These are not CLI commands. All use capacity 3 and GET requests with the same cache-aside rule as `REPLAY`.

| Sequence | Requests | FIFO hits / misses / evictions | LRU hits / misses / evictions | What it shows |
|---|---|---|---|---|
| P1: `a b c a d a` | 6 | 1 / 5 / 2 | 2 / 4 / 1 | LRU keeps `a` because `a` was used again |
| P2: Belady sequence `1 2 3 4 1 2 5 1 2 3 4 5` | 12 | 3 / 9 / 6 | 2 / 10 / 7 | FIFO is better here |
| P3: hot key `h` alternating with 100 unique keys | 200 | 66 / 134 / 131 | 99 / 101 / 98 | LRU is much better when one key is used again and again |
| P4: loop over 4 keys, 200 requests | 200 | 0 / 200 / 197 | 0 / 200 / 197 | both fail: the loop is larger than the cache |
| P5: Belady sequence repeated 40 times | 480 | 120 / 360 / 357 | 80 / 400 / 397 | FIFO is better again |

Why this happens: in P3 the hot key `h` is used every second request, so LRU never evicts it, while FIFO evicts it each time it becomes the oldest entry, and `h` then misses. In P2 and P5, the recency order that LRU follows leads it to evict a key just before it is needed; FIFO happens to avoid that for this pattern. These results show that the better policy depends on the request pattern, and no policy can be called always better.

The unit tests also contain the P1 sequence and check the same numbers (FIFO 1 hit, LRU 2 hits).

## E. Adaptive Policy

### Configured values

From `Cache.h`: `WINDOW_SIZE = 100` (W) and `EVAL_INTERVAL = 25` (E).

### How it works (from `Cache.cpp`)

1. **Rolling window.** Every GET sent to the main cache, hit or miss, is stored in a ring buffer of the latest 100 keys. PUT and REMOVE are not stored. When the buffer is full, the oldest key is overwritten.
2. **Evaluation interval.** The first evaluation happens at GET number 100. After that, one evaluation happens every 25 GETs (125, 150, ...).
3. **Shadow caches.** At an evaluation, both shadows are cleared and the 100 keys in the window are replayed into each in the same order. For each key: if it is present it is a hit; if it is missing it is a miss and the key is inserted, evicting by that shadow's own policy.
4. **Comparing hit counts.** The two shadow hit counts are compared. The policy with more hits is selected.
5. **Ties.** If the hit counts are equal, the active policy is kept.
6. **Changing the policy.** If the selected policy differs from the active one, `mode_` is changed and the switch counter goes up by one. The GET that triggered the evaluation was handled with the old policy; the new one applies from the next operation.
7. **Preserving main cache entries.** A switch only changes `mode_`. No node is moved, copied or deleted, and the hash table is not touched. Entries, statistics and the list order stay as they were. After a switch to LRU the existing list order is treated as the recency order; after a switch to FIFO it is treated as the insertion order. The same happens on a manual `MODE` change. Tests (for example `testMainSurvivesSwitch`) check that the entries and statistics survive switches.

The shadows start empty at every evaluation, so they do not copy the real contents of the main cache. They measure how the two policies would do on the latest 100 requests starting from nothing, including the misses needed to fill the cache.

### Conceptual effect of W and E

The following is analysis, not measurement. No other values of W and E were run; the experiments below use W = 100 and E = 25 only.

- A larger window makes the decision depend on more history. It is less affected by short random bursts, but it reacts more slowly when the workload changes, and each evaluation costs more because more requests are replayed. A smaller window reacts faster but each decision rests on less evidence, so random noise can change it more easily. If the window is small compared with the cache capacity, most of the window is spent on misses that fill the empty shadows, and ties become more likely.
- A shorter interval lets the policy change sooner and costs more total work, because evaluations happen more often. A longer interval is cheaper but leaves a bad policy in place for longer.

### Observed behavior in the experiments

In the experiments in section F, the Adaptive mode switched many times on workloads where FIFO and LRU gave nearly the same result (for example 15 switches in 37 evaluations on HOTSET 1000 15). This is consistent with decisions based on small differences between the shadow hit counts in one window, but the experiments were not designed to prove the cause.

## F. Workload Experiments

All experiments use the executable. Each session of the main and additional experiments (E1 to E5) was run twice and the two outputs were identical. The seed sweep sessions were run once. Seed 42 is the default seed; it is set explicitly with `SEED 42`. Capacity is 10 and the request count is 1000 for all main experiments. Percent values are `hits / (hits + misses)`, shown with two decimals as printed by the program.

To reproduce, start `./cache` and type, for example for E1:

    CREATE 10
    SEED 42
    WORKLOAD HOTSET 1000 15
    COMPARE

### Main experiments

| Id | Workload command | Requests | Capacity |
|---|---|---|---|
| E1 | `WORKLOAD HOTSET 1000 15` | 1000 | 10 |
| E2 | `WORKLOAD SCAN 1000` | 1000 | 10 |
| E3 | `WORKLOAD CHANGING 1000 100 15` | 1000 | 10 |

| Id | Policy | Hits | Misses | Hit rate | Evictions |
|---|---|---|---|---|---|
| E1 | FIFO | 667 | 333 | 66.70% | 323 |
| E1 | LRU | 661 | 339 | 66.10% | 329 |
| E1 | ADAPTIVE | 658 | 342 | 65.80% | 332 |
| E2 | FIFO | 0 | 1000 | 0.00% | 990 |
| E2 | LRU | 0 | 1000 | 0.00% | 990 |
| E2 | ADAPTIVE | 0 | 1000 | 0.00% | 990 |
| E3 | FIFO | 619 | 381 | 61.90% | 371 |
| E3 | LRU | 615 | 385 | 61.50% | 375 |
| E3 | ADAPTIVE | 630 | 370 | 63.00% | 360 |

| Id | Adaptive evaluations | Adaptive switches | Adaptive final policy |
|---|---|---|---|
| E1 | 37 | 15 | LRU |
| E2 | 37 | 0 | FIFO |
| E3 | 37 | 13 | LRU |

The evaluation count is the same in each run: with 1000 GETs, the formula gives (1000 - 100)/25 + 1 = 37.

### Additional experiments (hot set that fits in the cache)

| Id | Workload command | FIFO hits / misses / evict | LRU hits / misses / evict | ADAPTIVE hits / misses / evict | Evaluations / switches / final |
|---|---|---|---|---|---|
| E4 | `WORKLOAD HOTSET 1000 8` | 992 / 8 / 0 | 992 / 8 / 0 | 992 / 8 / 0 | 37 / 0 / FIFO |
| E5 | `WORKLOAD CHANGING 1000 100 8` | 920 / 80 / 70 | 922 / 78 / 68 | 920 / 80 / 70 | 37 / 0 / FIFO |

### Seed sweep (capacity 10, 1000 requests, seeds 1 to 5)

Hits only (misses = 1000 - hits).

| Workload | Seed | FIFO hits | LRU hits | ADAPTIVE hits | Adaptive switches | Adaptive final |
|---|---|---|---|---|---|---|
| `HOTSET 1000 15` | 1 | 645 | 665 | 668 | 11 | LRU |
| `HOTSET 1000 15` | 2 | 666 | 659 | 671 | 12 | FIFO |
| `HOTSET 1000 15` | 3 | 628 | 638 | 639 | 9 | LRU |
| `HOTSET 1000 15` | 4 | 647 | 642 | 636 | 13 | LRU |
| `HOTSET 1000 15` | 5 | 672 | 677 | 668 | 13 | LRU |
| `CHANGING 1000 100 15` | 1 | 621 | 621 | 626 | 13 | LRU |
| `CHANGING 1000 100 15` | 2 | 633 | 623 | 627 | 12 | FIFO |
| `CHANGING 1000 100 15` | 3 | 614 | 600 | 614 | 7 | LRU |
| `CHANGING 1000 100 15` | 4 | 600 | 605 | 599 | 15 | LRU |
| `CHANGING 1000 100 15` | 5 | 625 | 628 | 623 | 16 | FIFO |

### Explanation of the observed behavior

- **SCAN (E2).** Every key is used once, so no policy can ever produce a hit. All three policies have 0 hits and 990 evictions (1000 requests minus the 10 that fit). All keys in a window are different, so both shadows had 0 hits at every evaluation. That is a tie, so the Adaptive cache kept FIFO and made no switch. This agrees with the tie rule.
- **HOTSET (E1, E4).** In E4 the 8 hot keys fit in a cache of 10, so after the first 8 misses everything hits, and the three policies are identical. In E1 the hot set (15 keys) is larger than the cache (10 keys) and keys are chosen uniformly at random, so no key is more useful than another. FIFO and LRU are within about 2 percentage points of each other in all six runs (seed 42 and seeds 1 to 5), and the order changes with the seed (seed sweep: LRU is above FIFO for seeds 1, 3 and 5, and below it for seeds 2 and 4). No ranking between FIFO and LRU can be concluded from these runs.
- **CHANGING (E3, E5).** In E5 each group of 8 keys fits in the cache, so misses happen mostly after a phase change. In E3 each group has 15 keys, more than the capacity. Adaptive had the most hits in E3 with seed 42 (630 against 619 and 615), but in the seed sweep it had the most hits in only 2 of 5 seeds (seeds 1 and 3, the latter tied with FIFO) and the fewest in seeds 4 and 5. These runs do not show that Adaptive is consistently better.
- **Adaptive in general.** On these uniform random workloads the Adaptive result stayed in the same narrow range as FIFO and LRU. Adaptive cannot be expected to beat both policies, because it needs 100 GETs before its first decision, decides from a short window, and the policy it selects applies only to later requests. The hand-built sequences give a case where it does switch usefully:

| Sequence (capacity 3) | FIFO hits | LRU hits | ADAPTIVE hits | Evaluations / switches / final |
|---|---|---|---|---|
| P3: hot key alternating with unique keys, 200 requests | 66 | 99 | 83 | 5 / 1 / LRU |
| P5: Belady sequence repeated 40 times, 480 requests | 120 | 80 | 120 | 16 / 0 / FIFO |
| P6: P3 followed by the Belady sequence repeated 17 times, 404 requests | 117 | 133 | 128 | 13 / 2 / FIFO |

In P3 the Adaptive cache switched to LRU after its first evaluation and ended between FIFO and LRU, because the first 100 requests were served by FIFO. In P5 FIFO was already the better policy and no switch was needed. In P6 the workload changes from an LRU-friendly pattern to a FIFO-friendly one; the Adaptive cache made two switches and ended with 128 hits, above FIFO (117) but below LRU (133), because LRU was better over the whole run. These are results for these specific sequences only.

## G. Testing

### Compile and run

    g++ -std=c++17 -Wall -Wextra -pedantic tests.cpp Cache.cpp -o tests
    ./tests

    g++ -std=c++17 -Wall -Wextra -pedantic main.cpp Cache.cpp -o cache
    ./cache

Both compile commands produced no warnings and no errors in the final review.

### Results observed

`./tests` printed `Passed: 281, Failed: 0` and returned exit code 0. The checks fall into these categories (counts from running the suite with a counter around each test function):

| Category | Checks | What it covers |
|---|---|---|
| Core cache | 41 | create, invalid capacity, put, get, update, remove (head, tail, middle, empty), FIFO order and eviction, LRU order and eviction, counters, size, structure checks after mixed operations |
| Mode switching and clear | 37 | FIFO to LRU and back, switching to the same mode, data kept after switches, many switches, `CLEAR` (also on an empty cache), invariants after every step |
| Adaptive policy | 104 | enabling Adaptive, window recording, no evaluation before GET 100, evaluation schedule, latest-100 window, shadow simulation, shadows starting empty, tie keeps the policy, FIFO-better and LRU-better cases, switch counter, main cache surviving a switch, shadow statistics kept separate, leaving and re-entering Adaptive, `CLEAR` and `CREATE` in Adaptive mode, a long mixed Adaptive run |
| Workloads | 30 | seed handling (default, negative, invalid), HOTSET, SCAN and CHANGING generation, reproducibility, invalid parameters, a failed `WORKLOAD` keeping the stored workload |
| Replay | 23 | request order, rejection without cache, workload or with extra arguments, reset of the cache before replay, replay in FIFO, LRU and Adaptive, repeated replay, normal `GET` still not inserting on a miss |
| Compare | 46 | the three rejection cases, identical requests for all three policies, same capacity and empty start, known FIFO, LRU and Adaptive results (including PUT and REMOVE requests), hit-rate calculation and zero requests, evaluation and switch statistics, repeated `COMPARE`, main cache entries, statistics, mode, window, schedule and switch counter unchanged |
| **Total** | **281** | 235 from earlier phases and 46 for `COMPARE` |

Some of the compare tests compare the result with an independent reference simulation written inside `tests.cpp` (a plain vector-based FIFO and LRU model), not only with fixed numbers.

### Additional checks done during the final review

These were run during the final review, against the source code that is in the ZIP. Their code is not part of the ZIP.

- All tests and one command-line session (replay, compare, adaptive mode, invalid input) were compiled with AddressSanitizer and UndefinedBehaviorSanitizer and run. The sanitizers reported nothing (tests: 281 passed). Valgrind was not available and was not used.
- A temporary differential test ran random sequences of GET, PUT and REMOVE on the real `Cache` and on an independent vector-based reference, comparing the list order, mode, hits, misses, evictions, switch count, evaluation count and window contents after every operation. It covered 3000 random configurations (capacity 1 to 8, different key ranges, Adaptive on or off, both start policies), 1,503,668 compared operations, with no mismatch.
- A second temporary differential test added `MODE` changes, `setAdaptive`, `restartPolicy` and `CLEAR` to the random operations, again compared with an independent reference after every operation (4000 configurations, 5,403,755 compared operations, 20,408 adaptive evaluations and 3,151 policy switches exercised, no mismatch). A first version of this test rarely reached an evaluation because resets came too often; the operation mix was changed and the evaluation and switch counts above were checked, so the adaptive path really was covered.
- The evaluation schedule was also checked through the executable: after 99, 100, 124, 125, 149 and 150 GET requests in Adaptive mode, `STATS` showed 0, 1, 1, 2, 2 and 3 evaluations.
- Manual command-line checks: `CREATE`, `PUT`, `GET`, `REMOVE`, `MODE`, `CLEAR`, `DISPLAY`, `STATS`, all three workload types, `REPLAY` (three replays in a row gave identical output in FIFO, LRU and Adaptive modes), `COMPARE` (identical on repeat), and a long list of invalid inputs (missing or extra arguments, zero or negative numbers, numbers above the limit, unknown commands and modes). The `STATS` and `DISPLAY` output of the main cache was identical before and after two `COMPARE` commands in FIFO, LRU and Adaptive modes.

### Important edge cases covered

- Capacity 0 and negative capacity are rejected.
- Removing a missing key, removing from an empty cache, removing the first, last and middle nodes.
- Updating an existing key does not create a duplicate and does not move it in FIFO.
- Evaluation does not happen at GET 99, does at GET 100, not at 124, does at 125.
- Equal shadow hit counts keep the current policy.
- A policy switch keeps all entries and statistics.
- `COMPARE` and `REPLAY` reject a missing cache, a missing workload and extra arguments.
- A workload with no GET requests gives a hit rate of `N/A` instead of a division by zero.

## H. Limitations and Future Improvements

### Limitations of the current implementation

- The hash table is `std::unordered_map`, not a hand-written table.
- Keys cannot contain spaces. Values can.
- The workload is only kept in memory and is lost when the program exits.
- Only three workload types exist. They are uniform random or sequential, so they do not model skewed popularity.
- The window size (100) and the evaluation interval (25) are constants in `Cache.h`, not commands, and no other values were tested.
- The shadow caches start empty at every evaluation, so the decision includes warm-up misses and ignores what is really in the main cache.
- The shadow caches always insert a key after a miss, as `REPLAY` and `COMPARE` do. A `GET` typed by the user does not insert anything into the main cache, so in interactive use the shadows model a slightly different behavior from the main cache.
- Adaptive needs 100 GETs before the first decision; it never beats both policies by design.
- A policy switch treats the existing list order as the new policy's order, which is an approximation.
- `CLEAR` keeps the policy-switch counter. This is a documented decision.
- `COMPARE` always starts its Adaptive run with FIFO, and compares only the stored workload at the current capacity.
- Hit rates are rounded to two decimals, so 999,950 hits and 50 misses is printed as `100.00%`.
- Every evaluation re-simulates 100 requests twice, which makes Adaptive noticeably slower than plain FIFO or LRU.
- Measured times in section C come from single runs and are not a benchmark.

### Possible future improvements (not implemented)

- A hand-written hash table.
- LFU as a third policy.
- A Zipf (skewed) workload generator.
- Saving and loading workloads from files.
- CSV export of comparison results (`EXPORT` is a reserved name only).
- Charts or a graphical interface.
- Commands to change W and E, and experiments with other values.

## I. Conclusion

The project shows that no replacement policy wins everywhere. With hand-built sequences, LRU was clearly better when one key is reused often between other requests (P3: 99 hits against 66), and FIFO was better on the Belady sequence (P5: 120 hits against 80). On the three generated workloads, where keys are random or never repeat, FIFO and LRU were close and their order changed with the seed; with a scan, no policy can help.

The Adaptive mode is a simple way to follow the workload. It chooses by replaying recent requests through two shadow caches, keeps the main cache intact when it switches, and keeps its current policy on ties. In the experiments it changed policy in step with the pattern on the hand-built changing sequence (P6, ending between FIFO and LRU) and made no change on a scan, but on random workloads it switched often on small differences and was not consistently better than the best fixed policy. Its price is extra work, about `2*W/E` shadow operations per GET on average, plus the delay needed to collect a window.

The results are limited to the workloads, capacity (10 for the main experiments, 3 for the hand-built sequences) and constants (W = 100, E = 25) that were actually run.

## Appendix A: Harness for the hand-built sequences

The results in sections D and F (P1 to P6) come from this program. It is not part of the project. Save it as `patterns.cpp` in the project folder and build it with:

    g++ -std=c++17 -Wall -Wextra -pedantic patterns.cpp Cache.cpp -o patterns
    ./patterns

```cpp
#include "Workload.h"
#include <iostream>
#include <vector>
#include <string>

static std::vector<Request> seq(const std::vector<std::string>& keys) {
    std::vector<Request> out;
    for (const auto& k : keys) out.push_back({Op::GET, k, ""});
    return out;
}

static void show(const std::string& name, int cap, const std::vector<Request>& reqs) {
    CompareResult r = compareWorkload(cap, reqs);
    std::cout << name << " | capacity " << cap << " | requests " << reqs.size() << "\n";
    std::cout << "  FIFO     hits " << r.fifo.hits << " misses " << r.fifo.misses << " evictions " << r.fifo.evictions << "\n";
    std::cout << "  LRU      hits " << r.lru.hits << " misses " << r.lru.misses << " evictions " << r.lru.evictions << "\n";
    std::cout << "  ADAPTIVE hits " << r.adaptive.hits << " misses " << r.adaptive.misses << " evictions " << r.adaptive.evictions
              << " | evaluations " << r.evaluations << " switches " << r.switches
              << " final " << (r.finalMode == Mode::FIFO ? "FIFO" : "LRU") << "\n";
}

int main() {
    show("P1 a b c a d a", 3, seq({"a", "b", "c", "a", "d", "a"}));
    show("P2 Belady sequence 1 2 3 4 1 2 5 1 2 3 4 5", 3, seq({"1","2","3","4","1","2","5","1","2","3","4","5"}));
    std::vector<std::string> alt;
    for (int i = 0; i < 200; i++) alt.push_back(i % 2 == 0 ? "h" : "u" + std::to_string(i));
    show("P3 hot key h alternating with unique keys", 3, seq(alt));
    std::vector<std::string> cyc;
    for (int i = 0; i < 200; i++) cyc.push_back("c" + std::to_string(i % 4));
    show("P4 cyclic loop over 4 keys", 3, seq(cyc));
    std::vector<std::string> bel;
    for (int r = 0; r < 40; r++) for (auto k : {"1","2","3","4","1","2","5","1","2","3","4","5"}) bel.push_back(k);
    show("P5 Belady sequence repeated 40 times", 3, seq(bel));
    std::vector<std::string> phased = alt;
    for (int r = 0; r < 17; r++) for (auto k : {"1","2","3","4","1","2","5","1","2","3","4","5"}) phased.push_back(k);
    show("P6 P3 followed by Belady x17", 3, seq(phased));
}
```
