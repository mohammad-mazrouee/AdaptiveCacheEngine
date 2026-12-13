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
    std::cout << "\nPassed: " << passed << ", Failed: " << failed << "\n";
    return failed == 0 ? 0 : 1;
}
