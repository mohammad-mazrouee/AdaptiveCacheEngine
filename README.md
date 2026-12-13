# Adaptive Cache Engine - Phase 3

A terminal cache simulator written in C++17. The cache supports FIFO and LRU replacement, manual mode switching, clearing, and an Adaptive mode that picks the better of FIFO and LRU automatically using two shadow caches.

## Files

- `Cache.h`, `Cache.cpp` - the cache (manual doubly linked list + `std::unordered_map`) and the adaptive logic
- `main.cpp` - command line interface
- `tests.cpp` - automated tests (no manual input needed)

## Build and run

    g++ -std=c++17 -Wall -Wextra -pedantic main.cpp Cache.cpp -o cache
    ./cache

## Build and run the tests

    g++ -std=c++17 -Wall -Wextra -pedantic tests.cpp Cache.cpp -o tests
    ./tests

The test program prints PASS or FAIL for each check and returns exit code 0 only if all checks pass.

## Commands

| Command | Description |
|---|---|
| `CREATE capacity [FIFO\|LRU\|ADAPTIVE]` | New empty cache. Resets entries, statistics and all adaptive state. Capacity must be a positive integer. Default mode is FIFO. |
| `PUT key value` | Insert or update. The value may contain spaces. |
| `GET key` | Print the value (hit) or report a miss. |
| `REMOVE key` | Delete a key if it exists. |
| `MODE FIFO\|LRU\|ADAPTIVE` | Select the replacement mode. Entries and main statistics are kept. |
| `CLEAR` | Remove all entries and reset hits, misses and evictions. Capacity and mode are kept. In Adaptive mode the rolling window and shadow caches are cleared too. |
| `DISPLAY` | FIFO: oldest to newest. LRU: most recently used to least recently used. |
| `STATS` | Main cache statistics, plus adaptive tracking in Adaptive mode. |
| `EXIT` | Quit. |

Commands are not case sensitive. Keys cannot contain spaces.

Commands from later phases (`WORKLOAD`, `GENERATE`, `SEED`, `REPLAY`, `COMPARE`, `EXPORT`) print a message that they are not available yet.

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

`CLEAR` keeps the switch counter because the project description does not define it as a full adaptive reset. It also keeps the active policy and Adaptive mode.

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
- The hash table maps each key to its list node, so lookup, move and removal are O(1).
- `mode_` always holds the active policy (FIFO or LRU). A separate `adaptive_` flag says whether automatic selection is on.
- The two shadow caches are ordinary `Cache` objects created the first time Adaptive mode is turned on. They have their own list, hash table and counters, and never share anything with the main cache. They are never in Adaptive mode themselves.
- The rolling window is a fixed array of 100 keys used as a ring buffer.
- `Cache::isValid()` checks that the list and hash table agree, the size never exceeds capacity, the window is consistent, and the shadow caches are valid. The tests call it after operations.

## Limitations

- Keys cannot contain spaces.
- The window size and evaluation interval are compile-time constants, not commands.
- Adaptive evaluation replays 100 requests into two small caches every 25 GETs, which is fine for this project size but is not optimized.

## Not in Phase 3

Workload generators (Repeated Hot Set, Sequential Scan, Changing Hot Set), SEED, REPLAY, COMPARE, LFU, CSV export, GUI.
