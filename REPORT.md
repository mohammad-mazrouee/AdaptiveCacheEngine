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
- Four deterministic workload generators (HOTSET, SCAN, CHANGING and the Zipf workload ZIPF) with a settable seed.
- `REPLAY`, which runs the stored workload on the main cache.
- `COMPARE`, which runs the stored workload on three temporary caches (FIFO, LRU, Adaptive) and prints a report, without changing the main cache.
- An experiment history that stores the results of every `COMPARE` and `SWEEP`, `SWEEP` (comparison at many cache capacities), `EXPORT` (CSV file) and `CHARTS` (four SVG charts). These are the two bonus categories, described in section G.
- An automated test program with 386 checks.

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
| `WORKLOAD ZIPF N count s` | generate a Zipf (skewed popularity) workload |
| `REPLAY` | run the stored workload on the main cache |
| `COMPARE` | compare FIFO, LRU and Adaptive on the stored workload and record the result |
| `SWEEP minCapacity maxCapacity step` | compare the three policies at many capacities and record the results |
| `EXPORT filename.csv` | save the recorded results as a CSV file |
| `CHARTS` | draw SVG charts from the recorded results |
| `EXIT` | quit |

`GENERATE` is a reserved name. It is not implemented and only prints a "not available" message.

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

## G. Bonus Features: Zipf Workload and CSV Reporting

Two optional bonus categories were added in the last phase. Nothing in the cache, FIFO, LRU, Adaptive, HOTSET, SCAN, CHANGING, `REPLAY` or the existing `COMPARE` output was changed (`COMPARE` only prints one extra line about the saved result). Parts of this section are labeled **Theory** (explanation or calculation from the formulas and the code) and **Measured** (output of the program in the final review). Measurements use seed 42, one run each.

### G1. Zipf workload

**Theory.** Real access patterns are often skewed: a few records are requested very often and most are rarely requested. A Zipf distribution models this. With N keys ranked 1 to N, the probability of rank i is

    P(i) = (1 / i^s) / sum over j = 1..N of (1 / j^s)

N is the number of distinct keys. s is the concentration parameter. For s = 0 every weight `1 / i^0` is 1, so P(i) = 1/N and every key is equally likely. When s grows, `1 / i^s` shrinks faster for high ranks, so the first ranks take more of the probability and the rest take less. Dividing by the sum makes the probabilities add up to 1.

**Implementation (`Workload.h`).**

1. `Generator::zipfProbabilities(n, s)` calculates the N probabilities with `std::pow`.
2. `Generator::zipf(count, n, s)` restarts the `std::mt19937` engine from the current seed (same as the other generators), builds the running totals of the probabilities, and for each request draws `engine() / 2^32` (a number in [0, 1)) and finds the first rank with a running total above it, using `std::upper_bound`. The last running total is set to exactly 1.0 to avoid a rounding gap. The `std::uniform_real_distribution` class is not used, because its output can differ between compilers; the plain engine output is the same everywhere.
3. The key of rank i is `ZIPF_i`. All requests are GETs.
4. `zipfCommand` checks the input before generating: N and count must be integers from 1 to 1000000, and s must be a plain decimal number (digits and at most one dot) from 0 to 10. Negative values, text, `nan`, `inf`, exponent forms, missing or extra arguments are rejected and the stored workload is kept. The limit of 10 for s keeps `i^s` far below the largest `double`.

Time to generate: O(N + count * log N) and O(N) extra memory.

**Measured (Z1): share of requests on the most popular keys.** N = 100, 10000 requests, seed 42. "Theory" is the share calculated from the formula. "Measured" is counted in the generated sequence (the rank 1 share is printed by the `WORKLOAD` command; the top 10 share was counted with a temporary test program that is not in the ZIP).

| s | Rank 1, theory | Rank 1, measured | Top 10, theory | Top 10, measured | Distinct keys used |
|---|---|---|---|---|---|
| 0 | 1.00% | 1.02% | 10.00% | 10.30% | 100 |
| 0.5 | 5.38% | 5.55% | 27.01% | 26.99% | 100 |
| 1.0 | 19.28% | 19.37% | 56.46% | 56.26% | 100 |
| 1.2 | 27.75% | 27.82% | 68.49% | 68.84% | 100 |
| 1.5 | 41.44% | 41.40% | 82.70% | 83.24% | 100 |
| 2.0 | 61.16% | 61.26% | 94.79% | 94.91% | 78 |

The measured shares are within 0.17 percentage points (rank 1) and 0.54 points (top 10) of the calculated values. With s = 0 the 10000 requests used all 100 keys at about 1% each; with s = 2 only 78 keys appeared at all, because the rarest ranks have a very small probability.

**Measured (Z2): reproducibility.** `SEED 42`, `WORKLOAD ZIPF 100 10000 1.2` typed in two separate program runs gave byte-identical output (`cmp` reported no difference). With `SEED 7` the output differed (13 lines differed: the seed line, the seed and rank 1 share lines, and the 10 preview requests). The automated tests also compare full sequences.

### G2. Experiment history and CSV

**History.** `ExperimentHistory` (in `Workload.h`) is a `std::vector` of `ExperimentRecord` values. `compareCommand` receives a pointer to it and, after printing its report, adds the three rows of that run. `SWEEP` adds three rows per capacity. Each record is built from the `CompareResult` that `compareWorkload` produced by running real `Cache` objects, so no number is typed in. Each experiment gets the next experiment number. Records are never removed during the session, so several `COMPARE` and `SWEEP` runs, and several `EXPORT` commands, all see the full history. The history holds at most 5000 rows.

**CSV (`Report.h`).** `historyToCsv` writes the header and one line per record. The required fields are the first nine columns: algorithm, capacity, requests, hits, misses, hit rate, miss rate, evictions, policy switches. Five more columns say where the row came from (experiment number, COMPARE or SWEEP, workload type, parameters, seed). `hit_rate_percent` and `miss_rate_percent` are percentages with two decimals; they are empty when a workload has no GET requests. FIFO and LRU have no switches, so their `policy_switches` is 0. A field with a comma (the parameters) is put in double quotes, and a double quote inside a field is doubled, as the CSV format requires.

`EXPORT` checks the file name (must end in `.csv`, no control characters), refuses to export an empty history, writes through `std::ofstream`, and checks both that the file could be opened and that writing succeeded. Errors print a message and the program continues. An existing file is overwritten.

**Measured: example file.** The session in G5 exported 45 rows (15 experiments) plus the header. The header and the first rows:

    algorithm,capacity,requests,hits,misses,hit_rate_percent,miss_rate_percent,evictions,policy_switches,experiment_id,source,workload,parameters,seed
    FIFO,10,10000,4818,5182,48.18,51.82,5172,0,1,COMPARE,ZIPF,"N=100, count=10000, s=1.2",42
    LRU,10,10000,5455,4545,54.55,45.45,4535,0,1,COMPARE,ZIPF,"N=100, count=10000, s=1.2",42
    ADAPTIVE,10,10000,5446,4554,54.46,45.54,4544,1,1,COMPARE,ZIPF,"N=100, count=10000, s=1.2",42

### G3. Capacity sweep methodology

`SWEEP minCapacity maxCapacity step` calls the same `compareWorkload` function as `COMPARE` once per capacity. For each capacity:

1. A new FIFO cache, a new LRU cache and a new Adaptive cache are created (all empty; the Adaptive cache starts in FIFO with W = 100 and E = 25).
2. Each one receives the same request list in the same order. A GET miss inserts the key, as in `REPLAY`.
3. Hits, misses, evictions, the number of requests and the Adaptive switch count are recorded.

Because the caches are new objects, the main cache is never read or changed (`sweepCommand` does not even receive it). The sweep needs a stored workload but no main cache. To avoid unreasonable work, the parameters must be positive integers, `minCapacity <= maxCapacity`, `maxCapacity <= 1000000` and at most 50 capacities; the whole check, including free space in the history, happens before the first run, so a rejected sweep records nothing. The loop stops before the capacity counter could overflow `int`.

### G4. Charts

`CHARTS` writes four SVG files to `cache_charts/`. SVG is plain text, so the program writes it with `std::ofstream`. A bar is a `<rect>` whose height is `plotHeight * value / maxValue`; a line is a `<polyline>` through points placed with the same kind of scale; text uses `<text>`. All numbers come from the recorded results: chart 1 from the latest experiment; chart 2 from the most recent workload with at least two capacities; chart 3 from the Adaptive rows (latest 12); chart 4 from the capacity shared by most workload types. Each chart has a title, axis labels, a legend and value labels. If the data is not enough for a chart the program says why and does not draw it. Text taken from the history is escaped (`&`, `<`, `>`, `"`). Chart 4 compares workload types at one capacity so that the bars are comparable.

Files: `chart1_policy_hit_rates.svg`, `chart2_hit_rate_vs_capacity.svg`, `chart3_adaptive_switches.svg`, `chart4_workload_types.svg`.

In the final review the four files were created in the demonstration sessions and converted to images to check them by eye (title, labels, legend and values readable; the values on the bars and points matched the program output). The converter is not part of the project.

### G5. Measured results with the new features

Session used for the tables below (seed 42; all values copied from the program output):

    SEED 42
    WORKLOAD ZIPF 100 10000 1.2
    CREATE 10
    COMPARE
    SWEEP 5 50 5
    WORKLOAD HOTSET 1000 15
    COMPARE
    WORKLOAD SCAN 1000
    COMPARE
    WORKLOAD CHANGING 1000 100 15
    COMPARE
    WORKLOAD ZIPF 100 1000 1.2
    COMPARE
    EXPORT results.csv
    CHARTS

The result was 15 experiments (45 CSV rows) and 4 of 4 charts created. The HOTSET, SCAN and CHANGING numbers are identical to E1, E2 and E3 in section F, which also shows that the old features still behave as before.

**Z3: effect of s on the hit rate.** N = 100, 10000 requests, capacity 10, seed 42 (`CREATE 10`, then `SEED 42`, `WORKLOAD ZIPF 100 10000 s`, `COMPARE` for each s):

| s | FIFO hit rate | LRU hit rate | ADAPTIVE hit rate | Adaptive switches | Adaptive evaluations |
|---|---|---|---|---|---|
| 0 | 10.17% | 10.23% | 10.21% | 33 | 397 |
| 0.5 | 14.07% | 14.57% | 14.32% | 55 | 397 |
| 1.0 | 34.96% | 39.67% | 39.53% | 10 | 397 |
| 1.2 | 48.18% | 54.55% | 54.46% | 1 | 397 |
| 1.5 | 68.00% | 74.47% | 74.38% | 5 | 397 |
| 2.0 | 88.44% | 91.90% | 91.86% | 3 | 397 |

Hits and evictions for s = 1.2: FIFO 4818 hits and 5172 evictions, LRU 5455 and 4535, Adaptive 5446 and 4544. The evaluation count is (10000 - 100)/25 + 1 = 397 in every run.

**Z4: capacity sweep.** `WORKLOAD ZIPF 100 10000 1.2`, `SWEEP 5 50 5`, seed 42:

| Capacity | FIFO | LRU | ADAPTIVE | Adaptive switches |
|---|---|---|---|---|
| 5 | 33.65% | 37.94% | 37.82% | 9 |
| 10 | 48.18% | 54.55% | 54.46% | 1 |
| 15 | 57.62% | 64.43% | 64.33% | 3 |
| 20 | 64.20% | 70.67% | 70.62% | 3 |
| 25 | 68.94% | 74.94% | 74.87% | 5 |
| 30 | 73.02% | 78.51% | 78.36% | 7 |
| 35 | 76.46% | 81.25% | 81.01% | 1 |
| 40 | 78.95% | 83.99% | 79.15% | 1 |
| 45 | 81.73% | 86.01% | 81.73% | 0 |
| 50 | 83.90% | 87.96% | 83.90% | 0 |

The capacity 10 row equals the `COMPARE` result for the same workload (48.18%, 54.55%, 54.46%), as it should.

**Z5: workload types at capacity 10** (chart 4; ZIPF here is `WORKLOAD ZIPF 100 1000 1.2`):

| Workload | FIFO | LRU | ADAPTIVE | Adaptive switches |
|---|---|---|---|---|
| `HOTSET 1000 15` | 66.70% | 66.10% | 65.80% | 15 |
| `SCAN 1000` | 0.00% | 0.00% | 0.00% | 0 |
| `CHANGING 1000 100 15` | 61.90% | 61.50% | 63.00% | 13 |
| `ZIPF 100 1000 1.2` | 48.10% | 55.60% | 54.70% | 1 |

**Z6: main cache preservation (manual check).** A cache of capacity 3 in LRU mode held `a` and `b` with 1 hit. `STATS` and `DISPLAY` printed before and after `COMPARE` and `SWEEP 2 8 2` were identical. This is also covered by automated tests for FIFO, LRU and Adaptive main caches.

**Z7: a large run (time).** `WORKLOAD ZIPF 1000000 1000000 1.0` followed by `SWEEP 100 5000 500` (10 capacities, 1,000,000 requests each, 30 cache runs) took about 47 seconds on the review machine with the build command above (no optimization flag; one run, not a benchmark). Most of the time is Adaptive, which replays 100 requests into two shadow caches at every evaluation.

### G6. Interpretation

**Measured facts (seed 42, one run per setting).**

- The hit rate of all three policies rose with s in Z3 (FIFO from 10.17% to 88.44%).
- With s = 0 the three policies were within 0.06 points of each other. With s from 0.5 to 2.0, LRU had the highest hit rate, ahead of FIFO by 0.50, 4.71, 6.37, 6.47 and 3.46 points.
- Adaptive stayed within 0.25 points of LRU for every s in Z3, but in the sweep (Z4) it was close to FIFO instead of LRU at capacities 40, 45 and 50 (for example 83.90% against LRU 87.96% at capacity 50, with 0 switches).
- Adaptive switched many times when FIFO and LRU were almost equal (33 and 55 switches for s = 0 and 0.5) and few times when LRU was clearly better (1 to 10).

**Theory (explanations, not separately measured).**

- With s = 0 and capacity 10 of 100 equally likely keys, no policy can do better than about 10% in the long run, because every key is equally likely whatever is kept. The measured 10.17% to 10.23% matches.
- With skewed requests, the popular keys come back soon, so keeping recently used keys (LRU) tends to keep them. FIFO removes the oldest inserted key even if it was just used, so it can throw out a popular key. This fits the measured LRU advantage.
- Adaptive makes its choice from shadow caches that start empty at every evaluation and see only 100 requests. At large capacity most of those requests are first-time misses in both shadow caches, so the hit counts are often equal and, by design, a tie keeps the current policy. This is a likely reason for the sweep result at capacities 45 and 50, but no separate experiment was run to prove it.

The results are limited to seed 42, N = 100, the requests and capacities listed above, and W = 100 and E = 25. Another seed could change the small differences, such as the 0.06 to 0.25 point gaps.

## H. Testing

### Compile and run

    g++ -std=c++17 -Wall -Wextra -pedantic tests.cpp Cache.cpp -o tests
    ./tests

    g++ -std=c++17 -Wall -Wextra -pedantic main.cpp Cache.cpp -o cache
    ./cache

Both compile commands produced no warnings and no errors in the final review (g++ 13.3.0).

### Results observed

`./tests` printed `Passed: 386, Failed: 0` and returned exit code 0. The checks fall into these categories (counts from running the suite with a counter around each test function):

| Category | Checks | What it covers |
|---|---|---|
| Core cache | 41 | create, invalid capacity, put, get, update, remove (head, tail, middle, empty), FIFO order and eviction, LRU order and eviction, counters, size, structure checks after mixed operations |
| Mode switching and clear | 37 | FIFO to LRU and back, switching to the same mode, data kept after switches, many switches, `CLEAR` (also on an empty cache), invariants after every step |
| Adaptive policy | 104 | enabling Adaptive, window recording, no evaluation before GET 100, evaluation schedule, latest-100 window, shadow simulation, shadows starting empty, tie keeps the policy, FIFO-better and LRU-better cases, switch counter, main cache surviving a switch, shadow statistics kept separate, leaving and re-entering Adaptive, `CLEAR` and `CREATE` in Adaptive mode, a long mixed Adaptive run |
| Workloads | 30 | seed handling (default, negative, invalid), HOTSET, SCAN and CHANGING generation, reproducibility, invalid parameters, a failed `WORKLOAD` keeping the stored workload |
| Replay | 23 | request order, rejection without cache, workload or with extra arguments, reset of the cache before replay, replay in FIFO, LRU and Adaptive, repeated replay, normal `GET` still not inserting on a miss |
| Compare | 46 | the three rejection cases, identical requests for all three policies, same capacity and empty start, known FIFO, LRU and Adaptive results (including PUT and REMOVE requests), hit-rate calculation and zero requests, evaluation and switch statistics, repeated `COMPARE`, main cache entries, statistics, mode, window, schedule and switch counter unchanged |
| Zipf workload | 31 | probability formula, sum to 1, decreasing ranks, s = 0 uniform probabilities, same seed and parameters give the same sequence (different seed or s differ), key names and GET operations, uniform selection for s = 0 within a tolerance, more concentration for larger s, share of rank 1 close to its probability, `WORKLOAD ZIPF` command output, 22 invalid inputs rejected, stored workload kept, FIFO / LRU / Adaptive runs, Adaptive tracking, `COMPARE` equal to a direct run, `REPLAY` |
| CSV, history, sweep, export | 56 | header and column count, known values (FIFO, LRU, Adaptive), quoting of commas and quotes, empty rates, several `COMPARE` runs kept, experiment numbers, history limit, `SWEEP` rows for every capacity compared with separate runs, one-capacity and large-step sweeps, 16 invalid sweep inputs, main cache unchanged for FIFO, LRU and Adaptive, file contents, repeated export, file and folder errors, invalid names |
| Charts | 18 | no data, partial data (charts skipped with a reason), all four files, title, labels and legend, values taken from the recorded results, different data gives different charts, XML escaping, no chart from results without GETs, folder and file errors |
| **Total** | **386** | 281 from earlier phases (235 + 46 for `COMPARE`) and 105 for the bonus features |

The new tests use fixed seeds and tolerances (for example, with s = 0 and 20000 requests over 10 keys each key must be selected between 1600 and 2400 times, while about 2000 is expected). They do not depend on exact random outcomes except where the same seed is compared with itself. They create temporary files and folders named `tmp_test_*` and remove them at the end. Three deliberate changes to the code (a wrong Zipf exponent, a changed CSV header, a skipped sweep capacity) were tried during the review, and the tests failed for each of them.

Some of the compare tests compare the result with an independent reference simulation written inside `tests.cpp` (a plain vector-based FIFO and LRU model), not only with fixed numbers.

### Additional checks done during the final review

These were run during the final review, against the source code that is in the ZIP. Their code is not part of the ZIP.

- All tests and one command-line session (replay, compare, adaptive mode, invalid input) were compiled with AddressSanitizer and UndefinedBehaviorSanitizer and run. The sanitizers reported nothing (tests: 281 passed). Valgrind was not available and was not used.
- After the bonus phase the 386 tests and the command-line session of section G5 (plus invalid `EXPORT`, `SWEEP` and `CHARTS` inputs) were run again with AddressSanitizer and UndefinedBehaviorSanitizer. The sanitizers reported nothing.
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
- A workload with no GET requests gives a hit rate of `N/A` instead of a division by zero (empty fields in the CSV and no bar in the charts).
- `WORKLOAD ZIPF` with negative, non-numeric, `nan`, `inf` or too large values is rejected. `SWEEP` with a zero step, a minimum above the maximum or too many capacities is rejected. `EXPORT` to a missing folder, to a folder path or with the wrong extension fails with a message.

## I. Limitations and Future Improvements

### Limitations of the current implementation

- The hash table is `std::unordered_map`, not a hand-written table.
- Keys cannot contain spaces. Values can.
- The workload is only kept in memory and is lost when the program exits.
- Four workload types exist (HOTSET, SCAN, CHANGING, ZIPF). None of them mixes PUT or REMOVE requests; all generated requests are GETs.
- The window size (100) and the evaluation interval (25) are constants in `Cache.h`, not commands, and no other values were tested.
- The shadow caches start empty at every evaluation, so the decision includes warm-up misses and ignores what is really in the main cache.
- The shadow caches always insert a key after a miss, as `REPLAY` and `COMPARE` do. A `GET` typed by the user does not insert anything into the main cache, so in interactive use the shadows model a slightly different behavior from the main cache.
- Adaptive needs 100 GETs before the first decision; it never beats both policies by design.
- A policy switch treats the existing list order as the new policy's order, which is an approximation.
- `CLEAR` keeps the policy-switch counter. This is a documented decision.
- `COMPARE` always starts its Adaptive run with FIFO, and compares only the stored workload at the capacity of the main cache. `SWEEP` always starts Adaptive from FIFO as well.
- The experiment history lives in memory only (5000 rows at most) and is lost at exit unless exported. `EXPORT` overwrites an existing file without asking. CSV lines end with `\n`.
- `SWEEP` allows at most 50 capacities and can take long for very large workloads (about 47 seconds for 10 capacities with 1,000,000 requests, section G5).
- Charts are written to a fixed folder, `cache_charts`. Chart 1 shows only the latest experiment, chart 3 the latest 12 Adaptive results, and chart 4 compares workload types at one capacity only. Charts that have too little data are skipped, and an older file with the same name stays in the folder.
- The Zipf results in section G come from one seed and N = 100; they were not repeated for other seeds.
- Hit rates are rounded to two decimals, so 999,950 hits and 50 misses is printed as `100.00%`.
- Every evaluation re-simulates 100 requests twice, which makes Adaptive noticeably slower than plain FIFO or LRU.
- Measured times in section C come from single runs and are not a benchmark.

### Possible future improvements (not implemented)

- A hand-written hash table.
- LFU as a third policy.
- Saving and loading workloads from files.
- Choosing the output folder for charts, and charts with several seeds and error bars.
- A graphical interface.
- Commands to change W and E, and experiments with other values.

## J. Conclusion

The project shows that no replacement policy wins everywhere. With hand-built sequences, LRU was clearly better when one key is reused often between other requests (P3: 99 hits against 66), and FIFO was better on the Belady sequence (P5: 120 hits against 80). On the three generated workloads, where keys are random or never repeat, FIFO and LRU were close and their order changed with the seed; with a scan, no policy can help.

The Adaptive mode is a simple way to follow the workload. It chooses by replaying recent requests through two shadow caches, keeps the main cache intact when it switches, and keeps its current policy on ties. In the experiments it changed policy in step with the pattern on the hand-built changing sequence (P6, ending between FIFO and LRU) and made no change on a scan, but on random workloads it switched often on small differences and was not consistently better than the best fixed policy. Its price is extra work, about `2*W/E` shadow operations per GET on average, plus the delay needed to collect a window.

On the Zipf workload (section G), where some keys are much more popular than others, LRU had the highest hit rate in every measured case with s of 0.5 or more (for example 54.55% against 48.18% for FIFO at s = 1.2 and capacity 10). Adaptive followed LRU closely at capacity 10 and was close to FIFO at the largest capacities of the sweep.

The results are limited to the workloads, capacities (10 for the main experiments, 5 to 50 for the sweep, 3 for the hand-built sequences) and constants (W = 100, E = 25) that were actually run.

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
