#include "Cache.h"

#include <iostream>
#include <stdexcept>
#include <string>

static int passed = 0;
static int failed = 0;

static void check(bool ok, const std::string& name) {
    if (ok) {
        passed++;
        std::cout << "[PASS] " << name << "\n";
    } else {
        failed++;
        std::cout << "[FAIL] " << name << "\n";
    }
}

static bool throwsOnCapacity(int cap) {
    try {
        Cache c(cap);
        return false;
    } catch (const std::invalid_argument&) {
        return true;
    }
}

static std::string keys(const Cache& c) {
    std::string s;
    for (const auto& e : c.entries()) {
        s += e.first;
    }
    return s;
}

static void testCreate() {
    Cache c(3);
    check(c.capacity() == 3 && c.size() == 0, "create with valid capacity");
    check(c.mode() == Mode::FIFO, "default mode is FIFO");
    check(c.hits() == 0 && c.misses() == 0 && c.evictions() == 0,
          "new cache has zero statistics");
    check(c.hitRateText() == "N/A", "hit rate is N/A without GET");
}

static void testInvalidCapacity() {
    check(throwsOnCapacity(0), "reject capacity 0");
    check(throwsOnCapacity(-5), "reject negative capacity");
}

static void testPutAndGet() {
    Cache c(3);
    c.put("a", "1");
    check(c.contains("a") && c.size() == 1, "insert new key");
    std::string v;
    check(c.get("a", v) && v == "1", "get existing key");
    check(!c.get("zzz", v), "get missing key");
    check(c.isValid(), "structure valid after put and get");
}

static void testUpdate() {
    Cache c(3);
    c.put("a", "1");
    c.put("a", "2");
    std::string v;
    c.get("a", v);
    check(v == "2" && c.size() == 1, "update existing key without duplicate");
    check(c.isValid(), "structure valid after update");
}

static void testRemove() {
    Cache c(3);
    c.put("a", "1");
    c.put("b", "2");
    c.put("c", "3");
    check(c.remove("b") && !c.contains("b") && c.size() == 2,
          "remove existing key");
    check(c.isValid(), "structure valid after removing middle node");
    check(c.remove("a") && c.remove("c") && c.size() == 0,
          "remove head and tail nodes");
    check(c.isValid(), "structure valid after emptying cache");
    check(!c.remove("b"), "remove missing key");
    check(!c.remove("x") && c.size() == 0, "remove from empty cache");
    c.put("n", "1");
    check(c.size() == 1 && c.isValid(), "cache works after being emptied");
}

static void testFifo() {
    Cache c(3, Mode::FIFO);
    c.put("a", "1");
    c.put("b", "2");
    c.put("c", "3");
    check(keys(c) == "abc", "FIFO display shows insertion order");
    std::string v;
    c.get("a", v);
    check(keys(c) == "abc", "FIFO get does not change order");
    c.put("a", "10");
    check(keys(c) == "abc", "FIFO update keeps original position");
    c.put("d", "4");
    check(!c.contains("a") && keys(c) == "bcd", "FIFO evicts oldest entry");
    check(c.evictions() == 1 && c.size() == 3, "FIFO eviction counter and size");
    check(c.isValid(), "FIFO structure valid");
}

static void testLru() {
    Cache c(3, Mode::LRU);
    c.put("a", "1");
    c.put("b", "2");
    c.put("c", "3");
    check(keys(c) == "cba", "LRU display shows most recent first");
    std::string v;
    c.get("a", v);
    check(keys(c) == "acb", "LRU get moves entry to head");
    c.put("b", "20");
    check(keys(c) == "bac", "LRU update moves entry to head");
    c.put("d", "4");
    check(!c.contains("c") && keys(c) == "dba", "LRU evicts least recently used");
    check(c.evictions() == 1 && c.size() == 3, "LRU eviction counter and size");
    check(c.isValid(), "LRU structure valid");
}

static void testCounters() {
    Cache c(2, Mode::LRU);
    c.put("a", "1");
    std::string v;
    c.get("a", v);
    c.get("a", v);
    c.get("x", v);
    check(c.hits() == 2 && c.misses() == 1, "hit and miss counters");
    check(c.hitRateText() == "66.67%", "hit rate text");
    c.put("b", "2");
    c.put("c", "3");
    c.put("d", "4");
    check(c.evictions() == 2, "eviction counter after repeated inserts");
    check(c.hits() == 2 && c.misses() == 1, "put does not change hit or miss");
}

static void testSize() {
    Cache c(2);
    check(c.size() == 0, "size of empty cache");
    c.put("a", "1");
    c.put("b", "2");
    check(c.size() == 2, "size after two inserts");
    c.put("c", "3");
    check(c.size() == 2, "size never exceeds capacity");
    c.remove("b");
    check(c.size() == 1, "size after remove");
    Cache one(1, Mode::LRU);
    one.put("a", "1");
    one.put("b", "2");
    check(one.size() == 1 && one.contains("b") && one.isValid(),
          "capacity one cache");
}

static void testStress() {
    Cache f(5, Mode::FIFO);
    Cache l(5, Mode::LRU);
    std::string v;
    bool ok = true;
    for (int i = 0; i < 500; i++) {
        std::string k = "k" + std::to_string((i * 7) % 13);
        int op = i % 4;
        if (op == 0 || op == 1) {
            f.put(k, "v");
            l.put(k, "v");
        } else if (op == 2) {
            f.get(k, v);
            l.get(k, v);
        } else {
            f.remove(k);
            l.remove(k);
        }
        if (!f.isValid() || !l.isValid() || f.size() > 5 || l.size() > 5) {
            ok = false;
        }
    }
    check(ok, "invariants hold during mixed operations");
}

static void testSwitchFifoToLru() {
    Cache c(3, Mode::FIFO);
    c.put("a", "1");
    c.put("b", "2");
    c.put("c", "3");
    check(c.setMode(Mode::LRU), "switch FIFO to LRU reports a change");
    check(c.mode() == Mode::LRU && c.modeName() == "LRU", "mode is LRU after switch");
    check(keys(c) == "cba", "FIFO to LRU: newest becomes most recently used");
    std::string v;
    c.get("a", v);
    check(keys(c) == "acb", "LRU get moves entry after switch");
    c.put("d", "4");
    check(!c.contains("b") && keys(c) == "dac", "LRU eviction after switch from FIFO");
    check(c.isValid(), "valid after FIFO to LRU");
}

static void testSwitchLruToFifo() {
    Cache c(3, Mode::LRU);
    c.put("a", "1");
    c.put("b", "2");
    c.put("c", "3");
    std::string v;
    c.get("a", v);
    check(c.setMode(Mode::FIFO), "switch LRU to FIFO reports a change");
    check(c.mode() == Mode::FIFO, "mode is FIFO after switch");
    check(keys(c) == "bca", "LRU to FIFO: list order kept, newest last");
    c.get("b", v);
    check(keys(c) == "bca", "FIFO get does not change order after switch");
    c.put("c", "30");
    check(keys(c) == "bca", "FIFO update keeps position after switch");
    c.put("d", "4");
    check(!c.contains("b") && keys(c) == "cad", "FIFO eviction after switch from LRU");
    check(c.isValid(), "valid after LRU to FIFO");
}

static void testSameModeSwitch() {
    Cache c(3, Mode::LRU);
    c.put("a", "1");
    c.put("b", "2");
    check(!c.setMode(Mode::LRU), "switching to the active mode reports no change");
    check(keys(c) == "ba" && c.size() == 2 && c.isValid(), "same mode switch leaves cache unchanged");
}

static void testSwitchKeepsData() {
    Cache c(4, Mode::FIFO);
    c.put("a", "1");
    c.put("b", "2");
    c.put("c", "3");
    std::string v;
    c.get("a", v);
    c.get("zz", v);
    c.put("d", "4");
    c.put("e", "5");
    int h = c.hits();
    int m = c.misses();
    int e = c.evictions();
    c.setMode(Mode::LRU);
    check(c.size() == 4 && c.contains("b") && c.contains("e") && !c.contains("a"),
          "entries preserved during mode change");
    check(c.hits() == h && c.misses() == m && c.evictions() == e,
          "statistics preserved during mode change");
    c.get("b", v);
    check(v == "2", "values preserved during mode change");
    check(c.isValid(), "valid after mode change with data");
}

static void testManySwitches() {
    Cache c(3, Mode::FIFO);
    std::string v;
    bool ok = true;
    for (int i = 0; i < 200; i++) {
        c.setMode(i % 2 == 0 ? Mode::LRU : Mode::FIFO);
        std::string k = "k" + std::to_string((i * 5) % 7);
        int op = i % 3;
        if (op == 0) {
            c.put(k, "v");
        } else if (op == 1) {
            c.get(k, v);
        } else {
            c.remove(k);
        }
        if (!c.isValid() || c.size() > 3) {
            ok = false;
        }
    }
    check(ok, "repeated switching keeps invariants");
    Cache d(3, Mode::FIFO);
    d.put("a", "1");
    d.put("b", "2");
    d.put("c", "3");
    d.setMode(Mode::LRU);
    d.setMode(Mode::FIFO);
    d.setMode(Mode::LRU);
    d.setMode(Mode::FIFO);
    check(keys(d) == "abc" && d.size() == 3 && d.isValid(),
          "order unchanged after several round trips");
    d.put("x", "9");
    check(keys(d) == "bcx" && !d.contains("a"), "eviction correct after several switches");
}

static void testClear() {
    Cache c(3, Mode::LRU);
    c.put("a", "1");
    c.put("b", "2");
    c.put("c", "3");
    c.put("d", "4");
    std::string v;
    c.get("d", v);
    c.get("zz", v);
    c.clear();
    check(c.size() == 0 && c.entries().empty(), "clear removes all entries");
    check(!c.contains("b") && !c.contains("d"), "cleared keys are gone");
    check(c.hits() == 0 && c.misses() == 0 && c.evictions() == 0,
          "clear resets statistics");
    check(c.hitRateText() == "N/A", "hit rate is N/A after clear");
    check(c.capacity() == 3, "clear keeps capacity");
    check(c.mode() == Mode::LRU, "clear keeps mode");
    check(c.isValid(), "valid after clear");
    check(!c.get("a", v), "get after clear is a miss");
    c.put("x", "10");
    check(c.get("x", v) && v == "10" && c.size() == 1, "put and get work after clear");
    check(c.isValid(), "valid after reuse following clear");
}

static void testClearEmpty() {
    Cache c(2, Mode::FIFO);
    c.clear();
    check(c.size() == 0 && c.isValid(), "clear on empty cache");
    c.clear();
    check(c.capacity() == 2 && c.mode() == Mode::FIFO && c.isValid(),
          "clear twice keeps settings");
    c.put("a", "1");
    c.put("b", "2");
    c.put("c", "3");
    check(c.size() == 2 && keys(c) == "bc" && c.evictions() == 1,
          "eviction works after clear on empty cache");
}

static void testClearThenSwitch() {
    Cache c(2, Mode::FIFO);
    c.put("a", "1");
    c.put("b", "2");
    c.clear();
    c.setMode(Mode::LRU);
    c.put("x", "1");
    c.put("y", "2");
    std::string v;
    c.get("x", v);
    c.put("z", "3");
    check(!c.contains("y") && keys(c) == "zx" && c.isValid(),
          "LRU works after clear and switch");
}

static void testInvariantsEveryStep() {
    Cache c(3, Mode::FIFO);
    std::string v;
    bool ok = true;
    for (int i = 0; i < 300; i++) {
        std::string k = "k" + std::to_string((i * 3) % 5);
        int op = i % 7;
        if (op == 0 || op == 1) {
            c.put(k, "v");
        } else if (op == 2) {
            c.get(k, v);
        } else if (op == 3) {
            c.remove(k);
        } else if (op == 4) {
            c.setMode(c.mode() == Mode::FIFO ? Mode::LRU : Mode::FIFO);
        } else if (op == 5 && i % 5 == 0) {
            c.clear();
        }
        if (!c.isValid() || c.size() > c.capacity()) {
            ok = false;
        }
    }
    check(ok, "invariants valid after every operation in mixed run");
}

int main() {
    testCreate();
    testInvalidCapacity();
    testPutAndGet();
    testUpdate();
    testRemove();
    testFifo();
    testLru();
    testCounters();
    testSize();
    testStress();
    testSwitchFifoToLru();
    testSwitchLruToFifo();
    testSameModeSwitch();
    testSwitchKeepsData();
    testManySwitches();
    testClear();
    testClearEmpty();
    testClearThenSwitch();
    testInvariantsEveryStep();
    std::cout << "\nPassed: " << passed << ", Failed: " << failed << "\n";
    return failed == 0 ? 0 : 1;
}
