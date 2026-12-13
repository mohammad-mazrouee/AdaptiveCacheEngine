# Adaptive Cache Engine - Phase 1

A terminal cache simulator written in C++17. This phase provides the core cache with two fixed replacement policies, FIFO and LRU.

## Files

- `Cache.h`, `Cache.cpp` - the cache (manual doubly linked list + `std::unordered_map`)
- `main.cpp` - command line interface
- `tests.cpp` - automated tests (no manual input needed)

## Build and run

    g++ -std=c++17 main.cpp Cache.cpp -o cache
    ./cache

## Build and run the tests

    g++ -std=c++17 tests.cpp Cache.cpp -o tests
    ./tests

The test program prints PASS or FAIL for each check and returns exit code 0 only if all checks pass.

## Commands

| Command | Description |
|---|---|
| `CREATE capacity [FIFO\|LRU]` | New empty cache, resets entries and statistics. Capacity must be a positive integer. Default mode is FIFO. |
| `PUT key value` | Insert or update. The value may contain spaces. |
| `GET key` | Print the value (hit) or report a miss. |
| `REMOVE key` | Delete a key if it exists. |
| `DISPLAY` | FIFO: oldest to newest. LRU: most recently used to least recently used. |
| `STATS` | Capacity, entries, hits, misses, hit rate (N/A before any GET), evictions, mode. |
| `EXIT` | Quit. |

Commands are not case sensitive. Keys cannot contain spaces.

Commands from later phases (`MODE`, `WORKLOAD`, `GENERATE`, `SEED`, `REPLAY`, `COMPARE`, `EXPORT`) print a message that they are not available yet.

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

## Design notes

- The list uses two sentinel nodes (`head_` and `tail_`), so inserting and removing never need special cases for an empty list.
- The node right after `head_` is the newest (FIFO) or most recently used (LRU) entry. The node right before `tail_` is the one evicted.
- The hash table maps each key to its list node, so lookup, move and removal are O(1).
- `Cache::isValid()` checks that the list and the hash table agree and that the size never exceeds capacity. The tests call it after operations.
- The mode is stored in the cache object, so a new policy can be added in the same places where FIFO and LRU are handled.

## Not in Phase 1

Adaptive replacement, shadow caches, rolling request window, workload generation (Repeated Hot Set, Sequential Scan, Changing Hot Set), SEED, REPLAY, COMPARE, LFU, CSV export, GUI.
