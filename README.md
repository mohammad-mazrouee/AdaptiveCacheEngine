# Adaptive Cache Engine - Phase 2

A terminal cache simulator written in C++17. The cache supports two replacement policies, FIFO and LRU. Phase 2 adds switching the policy at run time and clearing the cache.

## Files

- `Cache.h`, `Cache.cpp` - the cache (manual doubly linked list + `std::unordered_map`)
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
| `CREATE capacity [FIFO\|LRU]` | New empty cache, resets entries and statistics. Capacity must be a positive integer. Default mode is FIFO. |
| `PUT key value` | Insert or update. The value may contain spaces. |
| `GET key` | Print the value (hit) or report a miss. |
| `REMOVE key` | Delete a key if it exists. |
| `MODE FIFO\|LRU` | Switch the active policy. Entries, order and statistics are kept. Reports if the mode is already active. |
| `CLEAR` | Remove all entries and reset hits, misses and evictions. Capacity and mode are kept. |
| `DISPLAY` | FIFO: oldest to newest. LRU: most recently used to least recently used. |
| `STATS` | Capacity, entries, hits, misses, hit rate (N/A before any GET), evictions, mode. |
| `EXIT` | Quit. |

Commands are not case sensitive. Keys cannot contain spaces.

Commands from later phases (`WORKLOAD`, `GENERATE`, `SEED`, `REPLAY`, `COMPARE`, `EXPORT`) print a message that they are not available yet.

## Example

    cache> CREATE 3 LRU
    cache> PUT a 1
    cache> PUT b 2
    cache> PUT c 3
    cache> GET a
    cache> PUT d 4
    cache> DISPLAY
    LRU order (most recently used -> least recently used):
    1. d = 4
    2. a = 1
    3. c = 3

## Mode switching

The list always keeps the newest (FIFO) or most recently used (LRU) entry at the front, so switching mode only changes the policy and does not touch the list. The current front entry becomes the newest FIFO entry or the most recently used LRU entry, and the existing order is the starting order for the new policy. After a switch:

- FIFO: GET does not change the order, and the oldest entry is evicted.
- LRU: GET and PUT of an existing key move the entry to the front, and the least recently used entry is evicted.

## Clearing

`CLEAR` deletes every node between the two sentinel nodes, relinks the sentinels to each other, empties the hash table and sets the counters to zero. The cache object, capacity and mode stay as they were, so `PUT` works right away.

## Input checks

`MODE` without an argument, with an unknown mode or with extra arguments prints a usage or error message. `CLEAR`, `GET`, `REMOVE`, `DISPLAY`, `STATS` and `EXIT` reject extra arguments. Commands other than `CREATE` print a message if no cache exists yet. `CREATE` rejects zero, negative, non-numeric and too large capacities.

## Design notes

- The list uses two sentinel nodes (`head_` and `tail_`), so inserting and removing never need special cases for an empty list.
- The node right after `head_` is the newest (FIFO) or most recently used (LRU) entry. The node right before `tail_` is the one evicted.
- The hash table maps each key to its list node, so lookup, move and removal are O(1).
- `Cache::isValid()` checks that the list and the hash table agree and that the size never exceeds capacity. The tests call it after operations.
- The mode is stored in the cache object, so a new policy can be added in the same places where FIFO and LRU are handled.

## Not in Phase 2

Adaptive replacement (`MODE ADAPTIVE` only prints a not-available message), shadow caches, rolling request window, workload generation (Repeated Hot Set, Sequential Scan, Changing Hot Set), SEED, REPLAY, COMPARE, LFU, CSV export, GUI.
