# Adaptive Cache Engine - Presentation and Oral Defense Material

This file helps you present and defend the project. All numbers come from the program and are the same as in `REPORT.md`. All function and file names are real names from the source code. Answers describe what the code actually does.

Three facts to be ready for, because they are easy to get wrong:

1. The hash table is `std::unordered_map` from the standard library. It is **not** hand-written. The doubly linked list **is** hand-written.
2. The window size (`WINDOW_SIZE = 100`) and the evaluation interval (`EVAL_INTERVAL = 25`) are fixed constants. They were not tuned and no other values were tested. Do not claim they are optimal.
3. Adaptive is **not** always better than FIFO or LRU. The experiments show this clearly.

---

## A. Short presentation outline (about 6 minutes)

### Slide 1 - Goal and problem (0:45)

- A cache is small and fast. When it is full, something must be removed. The rule for choosing it is the replacement policy.
- Different workloads favor different policies. FIFO removes the oldest entry. LRU removes the least recently used entry.
- Goal of the project: build a cache simulator with FIFO and LRU, then an Adaptive mode that chooses between them automatically, and compare all three on identical requests.
- Say: "The project is a terminal program in C++17. It has 386 automated checks and no external libraries."

### Slide 2 - Hash table and doubly linked list (1:00)

- Draw this picture:

      hash table (key -> node)            doubly linked list
      "a" ----------------------+      head_ <-> [d] <-> [a] <-> [c] <-> tail_
      "d" -------------------+  |               newest/       ^ evicted first
      "c" ----------------+  |  |               most recent    (tail_->prev)
                          +--+--+--> each entry exists once in both

- Hash table (`std::unordered_map<std::string, Node*>` named `table_`): key to node, so lookup does not walk the list. Average O(1).
- Doubly linked list (`struct Node` with `prev` and `next`, plus sentinel nodes `head_` and `tail_`): keeps the order. Unlinking a node and adding at the front are O(1) because a node knows both neighbors.
- Together: find the node with the hash table, reorder or remove it with the list.

### Slide 3 - FIFO and LRU (0:45)

- Both use the same list and the same hash table. The eviction is the same: remove the node before `tail_` (`evictOne`).
- The only difference: on a hit (or a PUT of an existing key), LRU moves the node to the front (`unlink` then `addFront`); FIFO does nothing.
- Example with capacity 3: requests `a b c a d a`. FIFO gets 1 hit, LRU gets 2 hits, because LRU keeps `a`.
- Neither is always better: on the Belady sequence FIFO is better (3 hits against 2 on 12 requests).

### Slide 4 - Adaptive policy and shadow caches (1:15)

- Constants in `Cache.h`: `WINDOW_SIZE = 100` (W), `EVAL_INTERVAL = 25` (E).
- The main cache keeps the last 100 GET keys in a ring buffer (`window_`). PUT and REMOVE are not recorded.
- It owns two shadow caches: one FIFO, one LRU, same capacity. They hold no real data for the user.
- At GET 100, then every 25 GETs (`evaluate`): clear both shadows, replay the 100 keys into both, compare the hit counts.
- More hits wins. Equal hits: keep the current policy. If the winner is different, only `mode_` changes and `switches_` goes up by one. No entry is moved or deleted.

### Slide 5 - Workload generation and COMPARE (0:45)

- Four generators in `Workload.h` (class `Generator`): `hotSet`, `scan`, `changing` and the bonus `zipf`. They use `std::mt19937` with a seed (default 42), so the same seed gives the same workload.
- `REPLAY` runs the stored workload on the main cache. `COMPARE` runs it on three temporary caches (FIFO, LRU, Adaptive starting from FIFO) and prints one table.
- Fairness: same capacity, empty start, zero statistics, same request order. `COMPARE` only reads the capacity of the main cache, so the main cache stays unchanged. A miss on GET is followed by a PUT of `data_<key>` (cache-aside).

### Slide 6 - Important experimental results (1:00)

Capacity 10, 1000 requests, seed 42 (from `REPORT.md`, section F):

| Workload | FIFO hits | LRU hits | ADAPTIVE hits | Adaptive switches |
|---|---|---|---|---|
| `HOTSET 1000 15` | 667 | 661 | 658 | 15 |
| `SCAN 1000` | 0 | 0 | 0 | 0 |
| `CHANGING 1000 100 15` | 619 | 615 | 630 | 13 |

Hand-built sequences, capacity 3 (section D and F):

| Sequence | FIFO hits | LRU hits | ADAPTIVE hits |
|---|---|---|---|
| hot key alternating with unique keys (200 requests) | 66 | 99 | 83 |
| Belady sequence repeated 40 times (480 requests) | 120 | 80 | 120 |
| first pattern, then Belady x17 (404 requests) | 117 | 133 | 128 |

What to say:

- SCAN: nothing repeats, so no policy can get a hit. Both shadows always tie at 0, so Adaptive never switches.
- The generated workloads are uniform random, so FIFO and LRU are close and their order changes with the seed (seed sweep in the report).
- The hand-built sequences show real differences in both directions. Adaptive followed the pattern changes but ended between the two policies, not above both.

### Slide 7 - Conclusion and limitations (0:30)

- Conclusion: no policy wins everywhere. Adaptive follows the workload but pays for it with extra work and a delay, and it is not consistently better than the best fixed policy.
- Limitations: hash table is `std::unordered_map`; W and E are untuned constants; shadows start empty at every evaluation; only four workload types, all GET-only; workloads and the experiment history are not saved automatically (only `EXPORT` writes the history to a CSV file).
- Not implemented (do not claim): LFU, GUI, saving workloads to files.

### Bonus slide A - Zipf workload (0:45)

- Real access is skewed: a few keys are very popular. `WORKLOAD ZIPF N count s` models this.
- Ranks 1 to N, key `ZIPF_i`. Probability of rank i: `P(i) = (1 / i^s) / sum over j of (1 / j^s)`.
- `s = 0`: every weight is 1, so all keys have probability 1/N (uniform). Larger `s`: the first ranks take more and more of the requests.
- How it is generated: compute the N probabilities, build running totals, draw a number in [0, 1) from the seeded `std::mt19937`, pick the first rank whose running total is above it (binary search). Same seed and parameters, same sequence.
- Measured (seed 42, N = 100, 10000 requests, `REPORT.md` G1): rank 1 gets 1.02% at s = 0, 19.37% at s = 1.0 and 61.26% at s = 2.0, close to the calculated 1.00%, 19.28% and 61.16%.
- Measured (capacity 10, `REPORT.md` G5): LRU 54.55% against FIFO 48.18% at s = 1.2; with s = 0 all three are about 10%.

### Bonus slide B - CSV reporting, SWEEP and charts (0:45)

- Every `COMPARE` and every capacity of a `SWEEP` adds three rows (FIFO, LRU, Adaptive) to an experiment history. The numbers come from the real cache objects.
- `SWEEP min max step`: for each capacity, three new empty caches get the same request list. The main cache is never touched.
- `EXPORT file.csv`: header plus one row per algorithm per experiment (algorithm, capacity, requests, hits, misses, hit rate, miss rate, evictions, policy switches, and five columns saying where the row came from). Commas in fields are quoted.
- `CHARTS`: four SVG files in `cache_charts/` written by the program itself (rectangles, lines, text). A chart without enough data is skipped with a message.
- Be honest: results are from one seed; the history is in memory until you export it.

---

## B. Important technical questions

### 1. Why use both a hash table and a doubly linked list?

Each structure alone is too slow for one job. A hash table finds a key quickly but has no order, so finding "the oldest" or "the least recently used" would need a scan. A linked list keeps the order, but finding a key needs a walk through the list, O(n). Together: `table_` gives the node for a key, and the list reorders or removes that node in O(1) (`unlink`, `addFront`, `evictOne`). Every entry exists once in the table and once in the list, and `isValid()` checks that both agree.

### 2. Why is lookup average O(1)?

`table_` is `std::unordered_map`. It hashes the key to a bucket, so a lookup only looks at one bucket. The library rehashes when the table gets too full, which keeps the average number of keys per bucket small and constant. So the average cost does not grow with the number of entries. This depends on the assumption that the hash function spreads the keys evenly. Hashing a key costs time proportional to its length; the keys here are short, so this is treated as constant.

### 3. What happens in the worst case?

If many keys land in the same bucket, a lookup compares against all of them, which is O(size). The size is never above the capacity `C`, so GET, PUT and REMOVE are O(C) in the worst case. An insert that triggers a rehash also costs O(size) once. With normal string keys and the standard hash function this is not expected, but it is the correct worst case, and the report states it.

### 4. How does FIFO differ from LRU?

In the code the only difference is one condition. In `Cache::get` and `Cache::put`, when the key exists and `mode_ == Mode::LRU`, the node is moved to the front with `unlink` and `addFront`. In FIFO nothing moves, so the list stays in insertion order. Eviction is identical: `evictOne` removes `tail_->prev`. So FIFO evicts the oldest entry, LRU evicts the entry that was used least recently. Example: capacity 3 and requests `a b c a d a` give FIFO 1 hit and LRU 2 hits.

### 5. How does the Adaptive policy work?

`get` calls `trackGet` when `adaptive_` is true. `trackGet` stores the key in the ring buffer `window_` (latest 100 GETs) and counts down `untilEval_`. At GET 100, and then every 25 GETs, it calls `evaluate`. `evaluate` clears both shadow caches, replays the window into both (`replay` does a `get` and a `put` on a miss), compares `fifoShadow_->hits()` with `lruShadow_->hits()`, and picks the policy with more hits. If that is different from `mode_`, it sets `mode_` and increases `switches_`.

### 6. Why are there two shadow caches?

The main cache runs only one policy, so it cannot show what the other policy would have done on the same requests. To compare FIFO and LRU fairly, both must run on the same window, each from an empty start. So there is one shadow per policy. They are ordinary `Cache` objects with their own list, hash table and counters, so they cannot disturb the main cache. This is the design reason; the project does not claim it is the only possible design.

### 7. Why is the window size 100?

`WINDOW_SIZE` is a constant in `Cache.h`. The honest answer: it is a fixed design value that was not tuned, and no other values were tested. The reasoning is conceptual. A larger window gives more evidence and less noise but reacts more slowly and costs more per evaluation (more replayed requests). A smaller window reacts faster but each decision rests on less data. 100 is large compared with the capacities used in the experiments (3 to 10) and still cheap (about 200 shadow operations per evaluation).

### 8. Why does evaluation happen every 25 GET requests?

`EVAL_INTERVAL` is also a fixed constant that was not tuned. It is a quarter of the window, so two evaluations share about 75% of their requests and the policy can react within 25 GETs instead of waiting for a whole new window. The price is cost: about `2 * 100 / 25 = 8` shadow operations per GET on average. A shorter interval would react sooner and cost more; a longer one would cost less and react later. For 1000 GETs this gives (1000 - 100) / 25 + 1 = 37 evaluations, which matches the experiments.

### 9. What happens when both shadow caches have equal hit counts?

`evaluate` starts with `Mode best = mode_;` and changes it only if `fifoHits > lruHits` or `lruHits > fifoHits`. With equal counts `best` stays equal to `mode_`, so nothing changes and `switches_` does not increase. The SCAN experiment shows this: both shadows have 0 hits at all 37 evaluations, so there are 0 switches.

### 10. What happens to existing entries during a policy switch?

Nothing is moved, copied or deleted. A switch is only `mode_ = best; switches_++;`. The list and `table_` are not touched, and the statistics are kept. The list order is simply read with the new policy's meaning: the front is treated as most recently used (LRU) or newest (FIFO). After a switch to LRU, the next hits start reordering the list. This is a simple approximation. A manual `MODE` command works the same way. The tests `testMainSurvivesSwitch` and `testSwitchKeepsData` check it.

### 11. Why do PUT and REMOVE not enter the adaptive GET window?

`trackGet` is called only from `Cache::get`. The decision is based on hit rate, and only GET produces a hit or a miss; PUT and REMOVE have no hit or miss. Be ready for the consequence: the shadows replay only GET keys and insert a key after every miss, so inserts caused by PUT and deletes caused by REMOVE are not modeled. Another visible effect: in interactive use, a typed `GET` miss does not insert anything into the main cache, but the shadows do insert on a miss. In the demonstration below, the main cache shows 0 hits while the shadows show 33 and 49 hits. This is a documented limitation, and `REPLAY` and `COMPARE` do not have this difference, because they insert after a miss in every cache.

### 12. What is the difference between REPLAY and COMPARE?

`REPLAY` runs the stored workload on the main cache: `replayWorkload` first calls `clear()` and `restartPolicy()`, so the main cache entries and statistics are replaced by the result of the replay, and only the current policy (or Adaptive) is tested. `COMPARE` calls `compareWorkload(capacity, requests)`. It builds three temporary `Cache` objects (FIFO, LRU, Adaptive starting with FIFO), runs the same requests through `replayWorkload` for each, and prints a table. The main cache is passed as `const Cache*` and only `capacity()` is read, so it is not changed. The tests check entries, statistics, mode, window, schedule and switch counter before and after.

### 13. Why can Adaptive perform worse than FIFO or LRU?

Several real reasons, all visible in the project:

- It needs 100 GETs before the first decision.
- It decides from the past: after a workload change, the old policy stays until the next evaluation.
- Each evaluation starts from empty shadow caches, so the comparison includes warm-up misses.
- On random workloads the shadow hit counts differ only by noise, so it switches often (15 switches in 37 evaluations on `HOTSET 1000 15`). In the seed sweep it had the fewest hits in 2 of 5 seeds for `HOTSET` and also for `CHANGING`.
- Switching only reinterprets the existing list order, which is an approximation.
- It costs more time than plain FIFO or LRU.

Example: on the mixed sequence it got 128 hits; LRU alone got 133.

### 14. What are the main limitations?

- The hash table is `std::unordered_map`, not hand-written.
- W = 100 and E = 25 are untuned constants.
- Shadows start empty at every evaluation and always insert after a miss.
- Four workload generators, all GET-only. The Zipf results were measured with one seed and N = 100.
- Workloads and the experiment history are kept in memory only (history: 5000 rows at most). `EXPORT` saves the history.
- Keys cannot contain spaces.
- `COMPARE` and `SWEEP` always start Adaptive from FIFO. `SWEEP` allows 50 capacities at most and is slow for very large workloads.
- Hit rates are rounded to two decimals, so 999,950 hits out of 1,000,000 prints as `100.00%`.
- Not implemented: LFU, GUI, saving workloads to files.

### 15. Which parts of the project demonstrate manual data structure implementation?

- The doubly linked list: `struct Node` (`prev`, `next`), the sentinels `head_` and `tail_`, and the functions `unlink`, `addFront` and `evictOne`, plus the loops in the destructor and in `clear()` that delete every node.
- Memory management with `new` and `delete` for nodes and for the two shadow caches (deleted in `~Cache`), and the deleted copy constructor and assignment so that raw pointers are never copied.
- The ring buffer for the rolling window: `window_`, `windowStart_`, `windowCount_` and the modulo indexing in `trackGet` and `windowKeys`.
- `isValid()`, which walks the list and checks every link against the hash table.

Not manual: the hash table (`std::unordered_map`), `std::vector`, `std::string` and `std::mt19937`.

### 16. What is the Zipf distribution, and what do N and s mean?

- It describes skewed popularity. N is the number of distinct keys. Rank 1 is the most popular and rank N the least popular. The probability of rank i is `(1 / i^s)` divided by the sum of `1 / j^s` for j = 1 to N, so the probabilities add up to 1.
- `s` controls the concentration. Larger `s` means a few top keys receive most of the requests.
- Example (calculated, N = 100): rank 1 has probability 1.00% at s = 0, 19.28% at s = 1 and 61.16% at s = 2. The program measured 1.02%, 19.37% and 61.26% with seed 42 and 10000 requests.

### 17. Why does s = 0 give uniform selection?

- Any number to the power 0 is 1, so `1 / i^0 = 1` for every rank. Every weight is equal, the sum is N, and each probability is 1/N. A test checks that with s = 0 each of 10 keys is selected between 1600 and 2400 times in 20000 requests (about 2000 expected).

### 18. How does the generator turn probabilities into requests?

- It builds the running totals of the probabilities (the last one is forced to 1.0), draws a number between 0 and 1 from the seeded `std::mt19937` (engine output divided by 2^32), and uses `std::upper_bound` to find the first rank whose running total is above the number. That is a binary search, O(log N) per request.
- I did not use `std::uniform_real_distribution`, because its output can differ between compilers; the plain engine output is identical everywhere, so the same seed gives the same sequence.

### 19. How do you know the Zipf workload is correct?

- Automated tests: the formula for N = 3 and s = 1, probabilities sum to 1 and fall with the rank, same seed and parameters give identical sequences, s = 0 is close to uniform, larger s gives more requests to the top keys, the share of rank 1 is close to its probability, and invalid inputs (negative s, `abc`, `nan`, `inf`, zero or too large N and count) are rejected.
- Measured check: the rank 1 and top 10 shares of generated sequences were within 0.17 and 0.54 percentage points of the calculated values (`REPORT.md`, G1). Say "close to", not "exactly": random sampling always differs a little from the theory.

### 20. How do COMPARE and SWEEP avoid changing the main cache, and is SWEEP fair?

- Both create new `Cache` objects, so the main cache is only read for its capacity (`SWEEP` does not even receive it). Tests check entries, statistics, mode, Adaptive window, schedule and switch counter for FIFO, LRU and Adaptive main caches.
- For every capacity `SWEEP` creates three empty caches with zero statistics (Adaptive starts in FIFO, W = 100, E = 25) and sends the same request list to each. It uses the same function as `COMPARE`, and the capacity 10 row of a sweep equals the `COMPARE` result.

### 21. What is in the CSV file and how are errors handled?

- One row per algorithm per experiment, with the required fields: algorithm, capacity, requests, hits, misses, hit rate, miss rate, evictions, policy switches. Extra columns say which experiment, whether it came from COMPARE or SWEEP, the workload, its parameters and the seed.
- A field with a comma (the parameters) is put in double quotes. The name must end in `.csv`. If the folder does not exist, the path is a folder, or there is nothing to export, the program prints a message and keeps running; the history is not changed by a failed export.

### 22. In the sweep, why did Adaptive not follow LRU at capacities 45 and 50?

- Measured: at capacity 50 FIFO 83.90%, LRU 87.96%, Adaptive 83.90%, with 0 switches.
- Explanation (from the code, not separately tested): the shadow caches start empty at every evaluation and see only the last 100 requests. With a large capacity most of those requests are first-time misses in both shadow caches, so hits are often equal, and a tie keeps the current policy (FIFO at the start). This is one of the documented limitations.

### 23. How are the SVG charts made, and what if there is not enough data?

- SVG is text. The program writes `<rect>`, `<polyline>`, `<circle>` and `<text>` elements. A bar height is `plotHeight * value / maxValue`. The values are read from the experiment history, so nothing is hardcoded. No library is needed; any browser opens the files.
- Each chart needs some data: chart 2 needs at least two capacities for the same workload, chart 4 needs at least two workload types at the same capacity. If the data is missing the program prints `Skipped ...` with the reason instead of drawing a misleading chart.

### 24. What is measured and what is theory in your report?

- Measured: program output with seed 42 (hit rates, switches, shares of the top keys, the example CSV, the 47-second large run). Theory: the formula, why s = 0 is uniform, why LRU tends to win on skewed requests, and why Adaptive can stay in FIFO at large capacity. The report labels both.

### Extra practice questions (short answers)

**Why sentinel nodes?** `head_` and `tail_` never hold data, so `unlink` and `addFront` never need a special case for an empty list or for the first and last node.

**Why is the copy constructor deleted?** `Cache` owns raw pointers. A shallow copy would make two caches delete the same nodes. Deleting the copy operations stops this at compile time.

**Why `engine() % size` instead of `std::uniform_int_distribution`?** The output of the distribution can differ between compilers, but `std::mt19937` and `%` give the same sequence everywhere, so the same seed reproduces the same workload. The cost is a tiny modulo bias, which is irrelevant here. The Zipf generator uses the same idea: the engine output divided by 2^32 instead of a distribution class.

**How do you know the program is correct?** 386 automated checks (including `isValid() after operations and comparisons with independent reference simulations in `tests.cpp`), a run with AddressSanitizer and UBSan, and temporary randomized comparisons against a reference model, described in `REPORT.md`, section H. Say these exactly; do not say "it is proven correct".

---

## C. Short code walkthrough

Be able to open each file and explain these names. Trace the example `a b c a d a` (capacity 3) by hand in both modes.

### `Cache.h`

- `enum class Mode { FIFO, LRU }`: the two active policies. Adaptive is not a `Mode`; it is the flag `adaptive_`.
- `WINDOW_SIZE` and `EVAL_INTERVAL`: the constants 100 and 25.
- `struct Node`: key, value, `prev`, `next`.
- Private data: `table_` (hash table), `head_` and `tail_` (sentinels), `window_`, `windowStart_`, `windowCount_` (ring buffer), `untilEval_` (countdown), `fifoShadow_` and `lruShadow_`, `startPolicy_`, `switches_`, `evaluations_`.

### `Cache.cpp`

| Name | What to explain |
|---|---|
| constructor and `~Cache` | creates the two sentinels; throws `std::invalid_argument` for capacity <= 0; the destructor deletes both shadows and every node |
| `unlink`, `addFront` | the four pointer assignments each; why the sentinels remove special cases |
| `evictOne` | removes `tail_->prev`, erases its key from `table_`, deletes the node, counts an eviction |
| `put` | existing key: update (and move in LRU); new key: evict if full, create node, `addFront`, add to `table_` |
| `get` | lookup, count hit or miss, move in LRU, then `trackGet` if `adaptive_` |
| `remove` | `unlink`, erase from `table_`, delete; not counted as an eviction |
| `setMode` | stops Adaptive if it is on, resets tracking, changes only `mode_` |
| `setAdaptive` | creates the shadows the first time, remembers `startPolicy_`, resets tracking |
| `restartPolicy` | in Adaptive mode puts `mode_` back to `startPolicy_`; used by replay so repeated replays are identical |
| `resetTracking` | empties the window, sets `untilEval_` to 100, zeroes `evaluations_`, clears the shadows; keeps `switches_` |
| `trackGet` | writes the key into the ring buffer, counts down, calls `evaluate` when the countdown reaches 0, then sets it to 25 |
| `replay` (static in `Cache.cpp`) | the shadow rule: `get`, and `put` if it was a miss |
| `evaluate` | the heart of Adaptive: clear shadows, replay the window, compare hits, apply the tie rule, switch |
| `clear` | deletes all nodes, empties `table_`, zeroes the statistics, calls `resetTracking` |
| `entries`, `windowKeys` | read-only views used by `DISPLAY`, `STATS` and the tests |
| `isValid` | walks the list and checks it against `table_`, plus window and shadow checks |
| `hitRateText` | formats the hit rate, or `N/A` when there are no GETs |

### `Workload.h`

- `struct Request`, `struct Workload`, `enum class Op`: a workload is a list of requests plus its type, parameters and seed.
- `class Generator` with `setSeed`, `hotSet`, `scan`, `changing`, `zipf`, `zipfProbabilities`, and the private `restart` and `pick`: the seeded generators. `scan` uses no randomness.
- `zipfCommand`, `parseDouble`: the Zipf command and its input checks.
- `ExperimentRecord`, `ExperimentHistory`: the stored results. `compareCommand` adds three rows after each report.
- `replayWorkload(Cache&, requests)`: `clear`, `restartPolicy`, then run every request with cache-aside on GET miss; returns `ReplayResult`.
- `compareWorkload(capacity, requests)`: three fresh caches, `runOne` on each, returns `CompareResult`.
- `compareCommand` and `compareRow`: the checks (extra arguments, no cache, no workload) and the report table. `rateText` formats hit rates.
- `workloadCommand`, `seedCommand`, `replayCommand`: command parsing. `parseInt` and `hasExtra` are the input helpers.

### `Report.h`

- `historyToCsv`, `csvField`, `exportCommand`, `validCsvName`, `writeTextFile`: CSV text and the `EXPORT` command.
- `sweepCommand`: validates the three numbers, then calls `compareWorkload` for each capacity and records the rows.
- `barChartSvg`, `lineChartSvg`: build the SVG text. `chartPolicies`, `chartCapacity`, `chartSwitches`, `chartWorkloads` choose the data of each chart or explain why there is not enough. `generateCharts` creates the folder and writes the files.

### `main.cpp`

- `main`: the command loop. Reads a line, makes the command upper case (`upper` from `Workload.h`), and calls `doCreate`, `doMode`, `doPut`, `doGet`, `doRemove`, `doClear`, `doDisplay`, `doStats`, or the workload commands.
- `doGet` prints `Adaptive: policy switched to ...` when a GET caused a switch.
- `notReady` handles the reserved name `GENERATE`. `SWEEP`, `EXPORT` and `CHARTS` call the functions in `Report.h` and share one `ExperimentHistory` object.

### `tests.cpp`

- `check(ok, name)`: prints PASS or FAIL for each of the 386 checks.
- Examples to know: `testFifo`, `testLru`, `testEvaluationSchedule` (evaluations at 100, 125, 150), `testShadowSimulation`, `testEqualKeepsPolicy`, `testMainSurvivesSwitch`, `testCompareKeepsMainCache`. New: `testZipfProbabilities`, `testZipfUniform`, `testZipfConcentration`, `testSweepRecords`, `testSweepAndCompareKeepMain`, `testExportErrors`, `testChartsPartialData`.
- Helpers `simulate` (independent vector-based FIFO/LRU model), `manualRun`, `snapshot`.

---

## D. Demonstration plan (about 2 minutes)

Build and start:

    g++ -std=c++17 -Wall -Wextra -pedantic main.cpp Cache.cpp -o cache
    ./cache

### Step 1 - FIFO behavior

    CREATE 3 FIFO
    PUT a 1
    PUT b 2
    PUT c 3
    GET a
    PUT d 4
    DISPLAY

Expected: `GET a` is a hit, `PUT d 4` prints `OK (one entry evicted)`, and `DISPLAY` shows `b`, `c`, `d`. Say: "In FIFO the hit on `a` did not protect it; `a` was the oldest, so it was evicted."

### Step 2 - LRU behavior (same commands)

    CREATE 3 LRU
    PUT a 1
    PUT b 2
    PUT c 3
    GET a
    PUT d 4
    DISPLAY

Expected: `DISPLAY` shows `d`, `a`, `c` (most recently used first). Say: "The hit moved `a` to the front, so `b` was evicted instead."

### Step 3 - Workload generation and seed

    SEED 7
    WORKLOAD HOTSET 20 4
    WORKLOAD SCAN 20

Expected: the first `WORKLOAD` prints `Workload generated: HOTSET` and the first 10 requests (`GET HOT_4`, `GET HOT_1`, `GET HOT_2`, ...). SCAN prints `SCAN_1`, `SCAN_2`, ... and says the seed is not used by SCAN. Say: "The same seed gives the same list every time."

### Step 4 - Adaptive mode with REPLAY

    CREATE 5 ADAPTIVE
    SEED 7
    WORKLOAD CHANGING 500 100 6
    REPLAY
    STATS

Expected from `REPLAY`: 500 requests, 400 hits, 100 misses, `80.00%`, 95 evictions, 17 evaluations, `2 (this replay)` switches, final policy FIFO. `STATS` shows the window `100 / 100`, `Evaluations done: 17`, and the last shadow results (`FIFO shadow hits: 82`, `LRU shadow hits: 75`). Say: "This is the rolling window and the two shadow caches at work."

### Step 5 - COMPARE

    COMPARE
    STATS

Expected: the `COMPARISON REPORT` table, with these rows:

    FIFO        404     96        80.80%      91
    LRU         384     116       76.80%      111
    ADAPTIVE    400     100       80.00%      95

followed by `Evaluations: 17`, `Policy switches: 2`, `Final policy: FIFO` and `Your main cache was not changed.` The second `STATS` is identical to the first one (400 hits, 100 misses, 2 switches, 17 evaluations). Say: "`COMPARE` used three temporary caches, so the main cache is untouched."

### Step 6 - Zipf workload (about 1 minute)

    SEED 42
    CREATE 10
    WORKLOAD ZIPF 100 10000 0
    WORKLOAD ZIPF 100 10000 1.2
    REPLAY
    COMPARE

Expected: for `s = 0` the line `Rank 1 key: ZIPF_1 is 1.02% of the requests` (all keys about equal); for `s = 1.2` the line `... is 27.82% of the requests` and a preview that starts `GET ZIPF_2`, `GET ZIPF_21`, `GET ZIPF_66`. `REPLAY` on the FIFO cache gives 4818 hits, 5182 misses, `48.18%`, 5172 evictions. `COMPARE` gives:

    FIFO        4818    5182      48.18%      5172
    LRU         5455    4545      54.55%      4535
    ADAPTIVE    5446    4554      54.46%      4544

with `Policy switches: 1` and `Saved as experiment #1 (1 recorded).` Say: "With s = 0 every key is equally likely. With s = 1.2 the popular keys dominate, and LRU keeps them better than FIFO." To show reproducibility, type `SEED 42` and the same `WORKLOAD ZIPF` command again: the preview is identical.

### Step 7 - SWEEP, EXPORT and CHARTS (about 1 minute)

    STATS
    SWEEP 5 50 5
    WORKLOAD HOTSET 1000 15
    COMPARE
    STATS
    EXPORT demo.csv
    CHARTS

Expected: the first `STATS` (4818 hits, 5182 misses, 5172 evictions) is identical to the second one, because `SWEEP` and `COMPARE` do not touch the main cache. (Run `SWEEP` while the Zipf workload from step 6 is still the stored one, before the `HOTSET` command.) The sweep table shows capacity 5 with `33.65%  37.94%  37.82%` and 9 switches, capacity 10 with `48.18%  54.55%  54.46%`, and capacity 50 with `83.90%  87.96%  83.90%`. After `SWEEP` the program says `11 experiments recorded in total`, and the `HOTSET` compare becomes experiment #12. `EXPORT demo.csv` prints `Exported 36 rows (12 experiments) to demo.csv`. `CHARTS` prints `4 of 4 charts created in cache_charts/`. Open `cache_charts/chart2_hit_rate_vs_capacity.svg` in a browser to show the hit rate rising with capacity, and open `demo.csv` to show the header and rows. Say: "Every number in the file and the charts comes from the experiments that ran in this session."

Finish with `EXIT`.

### Optional: see Adaptive switch live (copy this into a Linux or WSL terminal)

    (echo "CREATE 3 ADAPTIVE"; for i in $(seq 1 110); do if [ $((i%2)) -eq 0 ]; then echo "GET h"; else echo "GET u$i"; fi; done; echo STATS; echo EXIT) | ./cache | grep -E "switched|Policy:|Evaluations done|shadow hits"

Expected: `Adaptive: policy switched to LRU`, `Policy: LRU (active)`, `Evaluations done: 1`, `FIFO shadow hits: 33 (33.00%)` and `LRU shadow hits: 49 (49.00%)`. The key `h` repeats every second request, so LRU would have kept it. If someone asks why the main cache shows 0 hits here, use the answer to question 11.

### If something goes wrong

Run `./tests` after building it with `g++ -std=c++17 -Wall -Wextra -pedantic tests.cpp Cache.cpp -o tests`. It should print `Passed: 386, Failed: 0`.
