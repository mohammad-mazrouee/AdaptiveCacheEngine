#include "Cache.h"
#include "Report.h"
#include "Workload.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <memory>
#include <string>
#include <vector>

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

static void getKey(Cache& c, const std::string& k) {
    std::string v;
    c.get(k, v);
}

static void getAll(Cache& c, const std::vector<std::string>& seq) {
    for (const auto& k : seq) {
        getKey(c, k);
    }
}

static std::vector<std::string> lruSeq(int n) {
    std::vector<std::string> out;
    for (int i = 0; i < n; i++) {
        out.push_back(i % 2 == 0 ? "h" : "u" + std::to_string(i));
    }
    return out;
}

static std::vector<std::string> fifoSeq(int n) {
    const std::string pat = "abcadbcd";
    std::vector<std::string> out;
    for (int i = 0; i < n; i++) {
        out.push_back(std::string(1, pat[i % 8]));
    }
    return out;
}

static std::vector<std::string> distinctSeq(int n, int from) {
    std::vector<std::string> out;
    for (int i = 0; i < n; i++) {
        out.push_back("d" + std::to_string(from + i));
    }
    return out;
}

static std::vector<std::string> repeatSeq(int n, const std::string& key) {
    return std::vector<std::string>(n, key);
}

static std::vector<std::string> lastN(const std::vector<std::string>& seq, int n) {
    int start = static_cast<int>(seq.size()) - n;
    if (start < 0) {
        start = 0;
    }
    return std::vector<std::string>(seq.begin() + start, seq.end());
}

static int naiveHits(const std::vector<std::string>& seq, int cap, bool lru,
                     std::vector<std::string>& order) {
    order.clear();
    int hits = 0;
    for (const auto& k : seq) {
        int pos = -1;
        for (size_t i = 0; i < order.size(); i++) {
            if (order[i] == k) {
                pos = static_cast<int>(i);
            }
        }
        if (pos >= 0) {
            hits++;
            if (lru) {
                order.erase(order.begin() + pos);
                order.push_back(k);
            }
        } else {
            if (static_cast<int>(order.size()) == cap) {
                order.erase(order.begin());
            }
            order.push_back(k);
        }
    }
    return hits;
}

static std::vector<std::string> keyList(const Cache* c) {
    std::vector<std::string> out;
    for (const auto& e : c->entries()) {
        out.push_back(e.first);
    }
    return out;
}

static std::vector<std::string> reversed(std::vector<std::string> v) {
    return std::vector<std::string>(v.rbegin(), v.rend());
}

static void testAdaptiveEnable() {
    Cache c(3, Mode::LRU);
    check(!c.adaptive(), "adaptive is off by default");
    check(c.shadow(Mode::FIFO) == nullptr, "no shadow caches before adaptive");
    check(c.setAdaptive(), "MODE ADAPTIVE enables adaptive mode");
    check(c.adaptive(), "adaptive flag is set");
    check(c.mode() == Mode::LRU, "LRU policy preserved when entering adaptive");
    check(!c.setAdaptive(), "enabling adaptive twice reports no change");
    check(c.shadow(Mode::FIFO) != nullptr && c.shadow(Mode::LRU) != nullptr,
          "both shadow caches exist in adaptive mode");
    check(c.shadow(Mode::FIFO)->capacity() == 3 && c.shadow(Mode::LRU)->capacity() == 3,
          "shadow capacity equals main capacity");
    check(c.shadow(Mode::FIFO)->mode() == Mode::FIFO && c.shadow(Mode::LRU)->mode() == Mode::LRU,
          "shadow policies are FIFO and LRU");
    Cache f(3, Mode::FIFO);
    f.setAdaptive();
    check(f.mode() == Mode::FIFO, "FIFO policy preserved when entering adaptive");
    check(c.isValid() && f.isValid(), "valid after enabling adaptive");
}

static void testWindowRecording() {
    Cache c(3);
    c.put("a", "1");
    c.setAdaptive();
    getKey(c, "a");
    getKey(c, "zz");
    getKey(c, "a");
    std::vector<std::string> expect = {"a", "zz", "a"};
    check(c.windowKeys() == expect && c.windowSize() == 3,
          "GET hits and misses are recorded in order");
    check(c.hits() == 2 && c.misses() == 1, "main counters match recorded GETs");
    c.put("x", "2");
    c.put("a", "3");
    c.remove("a");
    c.remove("nothing");
    check(c.windowKeys() == expect && c.windowSize() == 3,
          "PUT and REMOVE do not enter the window");
    check(c.isValid(), "valid after window recording");
}

static void testNoEarlyEvaluation() {
    Cache c(3);
    c.setAdaptive();
    getAll(c, lruSeq(99));
    check(c.evaluations() == 0 && c.switches() == 0, "no evaluation before 100 GETs");
    check(c.windowSize() == 99 && c.untilEval() == 1, "window filled 99, one GET remaining");
    check(c.shadow(Mode::FIFO)->size() == 0 && c.shadow(Mode::LRU)->size() == 0 &&
              c.mode() == Mode::FIFO,
          "shadows untouched and policy unchanged before first evaluation");
}

static void testEvaluationSchedule() {
    Cache c(3);
    c.setAdaptive();
    getAll(c, distinctSeq(100, 0));
    check(c.evaluations() == 1, "first evaluation exactly at GET 100");
    check(c.untilEval() == EVAL_INTERVAL, "next evaluation 25 GETs away");
    getAll(c, distinctSeq(24, 100));
    check(c.evaluations() == 1 && c.untilEval() == 1, "no evaluation at GET 124");
    getKey(c, "e124");
    check(c.evaluations() == 2, "second evaluation at GET 125");
    getAll(c, distinctSeq(24, 200));
    check(c.evaluations() == 2, "no evaluation at GET 149");
    getKey(c, "e150");
    check(c.evaluations() == 3, "third evaluation at GET 150");
}

static void testWindowLatest() {
    Cache c(3);
    c.setAdaptive();
    auto seq = distinctSeq(150, 0);
    getAll(c, seq);
    check(c.windowSize() == WINDOW_SIZE && c.windowKeys() == lastN(seq, 100),
          "window holds only the latest 100 GETs in order");
    check(c.windowKeys().front() == "d50" && c.windowKeys().back() == "d149",
          "window oldest and newest keys");
    getAll(c, distinctSeq(7, 150));
    auto more = distinctSeq(157, 0);
    check(c.windowSize() == 100 && c.windowKeys() == lastN(more, 100),
          "window keeps rolling after more GETs");
}

static void checkShadows(const Cache& c, const std::vector<std::string>& seq, const std::string& tag) {
    std::vector<std::string> fo;
    std::vector<std::string> lo;
    int fh = naiveHits(seq, c.capacity(), false, fo);
    int lh = naiveHits(seq, c.capacity(), true, lo);
    const Cache* f = c.shadow(Mode::FIFO);
    const Cache* l = c.shadow(Mode::LRU);
    check(f->hits() == fh && keyList(f) == fo, tag + ": FIFO shadow matches FIFO simulation");
    check(l->hits() == lh && keyList(l) == reversed(lo), tag + ": LRU shadow matches LRU simulation");
    check(f->hits() + f->misses() == 100 && l->hits() + l->misses() == 100,
          tag + ": both shadows saw all 100 requests");
    check(c.windowKeys() == seq, tag + ": both shadows replay the same window");
}

static void testShadowSimulation() {
    Cache c(3);
    c.setAdaptive();
    auto s1 = lruSeq(100);
    getAll(c, s1);
    checkShadows(c, s1, "hot key sequence");
    Cache d(3);
    d.setAdaptive();
    auto s2 = fifoSeq(100);
    getAll(d, s2);
    checkShadows(d, s2, "cyclic sequence");
    Cache e(2);
    e.setAdaptive();
    auto s3 = fifoSeq(100);
    getAll(e, s3);
    checkShadows(e, s3, "capacity two");
}

static void testShadowsStartEmpty() {
    Cache c(3);
    c.setAdaptive();
    getAll(c, repeatSeq(100, "A"));
    check(c.shadow(Mode::FIFO)->hits() == 99 && c.shadow(Mode::LRU)->hits() == 99,
          "first evaluation hit counts");
    auto next = distinctSeq(25, 0);
    getAll(c, next);
    check(c.evaluations() == 2, "second evaluation ran");
    std::vector<std::string> window = repeatSeq(75, "A");
    window.insert(window.end(), next.begin(), next.end());
    check(c.windowKeys() == window, "second window is the latest 100 GETs");
    check(c.shadow(Mode::FIFO)->hits() == 74 && c.shadow(Mode::LRU)->hits() == 74,
          "shadows restarted from empty for the second evaluation");
    checkShadows(c, window, "second evaluation");
}

static void testEqualKeepsPolicy() {
    Cache f(3, Mode::FIFO);
    f.setAdaptive();
    getAll(f, distinctSeq(100, 0));
    check(f.mode() == Mode::FIFO && f.switches() == 0 && f.evaluations() == 1,
          "equal hits keep FIFO");
    Cache l(3, Mode::LRU);
    l.setAdaptive();
    getAll(l, distinctSeq(100, 0));
    check(l.mode() == Mode::LRU && l.switches() == 0, "equal hits keep LRU");
    Cache r(3, Mode::LRU);
    r.setAdaptive();
    getAll(r, repeatSeq(100, "same"));
    check(r.shadow(Mode::FIFO)->hits() == r.shadow(Mode::LRU)->hits() &&
              r.mode() == Mode::LRU && r.switches() == 0,
          "equal non-zero hits keep the active policy");
}

static void testFifoBetter() {
    auto seq = fifoSeq(100);
    std::vector<std::string> o;
    check(naiveHits(seq, 3, false, o) > naiveHits(seq, 3, true, o),
          "test sequence favors FIFO");
    Cache c(3, Mode::LRU);
    c.setAdaptive();
    getAll(c, seq);
    check(c.shadow(Mode::FIFO)->hits() > c.shadow(Mode::LRU)->hits(),
          "FIFO shadow has more hits");
    check(c.mode() == Mode::FIFO && c.switches() == 1, "better FIFO result selects FIFO");
}

static void testLruBetter() {
    auto seq = lruSeq(100);
    std::vector<std::string> o;
    check(naiveHits(seq, 3, true, o) > naiveHits(seq, 3, false, o),
          "test sequence favors LRU");
    Cache c(3, Mode::FIFO);
    c.setAdaptive();
    getAll(c, seq);
    check(c.shadow(Mode::LRU)->hits() > c.shadow(Mode::FIFO)->hits(),
          "LRU shadow has more hits");
    check(c.mode() == Mode::LRU && c.switches() == 1, "better LRU result selects LRU");
}

static void testSwitchCounter() {
    Cache c(3, Mode::FIFO);
    c.setAdaptive();
    getAll(c, lruSeq(150));
    check(c.evaluations() == 3 && c.mode() == Mode::LRU && c.switches() == 1,
          "counter increases only when the policy actually changes");
    Cache a(3, Mode::FIFO);
    a.setAdaptive();
    getAll(a, fifoSeq(100));
    check(a.mode() == Mode::FIFO && a.switches() == 0, "selecting the active policy keeps the counter");
    Cache b(3, Mode::LRU);
    b.setAdaptive();
    getAll(b, lruSeq(100));
    check(b.mode() == Mode::LRU && b.switches() == 0, "LRU already active keeps the counter");
    Cache m(3, Mode::LRU);
    m.setAdaptive();
    getAll(m, fifoSeq(100));
    check(m.switches() == 1 && m.mode() == Mode::FIFO, "counter is exactly one after a change");
}

static void testMainSurvivesSwitch() {
    Cache c(3);
    c.put("h", "1");
    c.put("b", "2");
    c.put("c", "3");
    c.setAdaptive();
    getAll(c, lruSeq(100));
    check(c.mode() == Mode::LRU && c.switches() == 1, "automatic switch to LRU happened");
    check(c.size() == 3 && c.contains("h") && c.contains("b") && c.contains("c"),
          "main entries survive automatic switch");
    std::vector<std::string> order = {"c", "b", "h"};
    check(keyList(&c) == order, "list order preserved at switch time");
    std::string v;
    check(c.get("b", v) && v == "2", "values survive automatic switch");
    check(c.isValid(), "main structure valid after automatic switch");
    c.put("d", "4");
    check(!c.contains("h") && c.size() == 3, "PUT follows the new LRU policy");
    std::vector<std::string> expect = {"d", "b", "c"};
    check(keyList(&c) == expect && c.isValid(), "order after eviction under new policy");
    c.get("c", v);
    expect = {"c", "d", "b"};
    check(keyList(&c) == expect, "GET follows the new LRU policy");
}

static void testShadowStatsSeparate() {
    Cache c(3);
    c.put("h", "1");
    c.put("b", "2");
    c.put("c", "3");
    c.setAdaptive();
    getAll(c, lruSeq(100));
    check(c.hits() == 50 && c.misses() == 50, "main counters count only main GETs");
    check(c.evictions() == 0, "shadow evictions do not change main evictions");
    check(c.shadow(Mode::FIFO)->evictions() > 0 && c.shadow(Mode::LRU)->evictions() > 0,
          "shadows count their own evictions");
    check(c.shadow(Mode::LRU)->hits() == 49,
          "shadow started empty, not from main cache contents");
    check(c.size() == 3 && c.capacity() == 3, "main size and capacity unaffected");
    check(c.hits() + c.misses() == 100, "main total equals number of GETs");
}

static void testAdaptiveToManual() {
    Cache c(3, Mode::FIFO);
    c.setAdaptive();
    getAll(c, lruSeq(50));
    check(c.setMode(Mode::LRU), "leaving adaptive for LRU changes the policy");
    check(!c.adaptive() && c.mode() == Mode::LRU, "adaptive stopped, LRU active");
    check(c.windowSize() == 0, "window cleared when adaptive stops");
    getAll(c, fifoSeq(300));
    check(c.evaluations() == 0 && c.switches() == 0 && c.windowSize() == 0 &&
              c.mode() == Mode::LRU,
          "no automatic switching after manual LRU");
    check(c.shadow(Mode::FIFO)->size() == 0 && c.isValid(), "shadows idle after leaving adaptive");

    Cache d(3, Mode::LRU);
    d.setAdaptive();
    getAll(d, fifoSeq(100));
    check(d.mode() == Mode::FIFO && d.switches() == 1, "adaptive moved to FIFO");
    check(!d.setMode(Mode::FIFO), "manual FIFO while FIFO is active changes no policy");
    check(!d.adaptive(), "manual FIFO still stops adaptive");
    getAll(d, lruSeq(300));
    check(d.mode() == Mode::FIFO && d.evaluations() == 0 && d.switches() == 1,
          "no automatic switching after manual FIFO");
    check(d.isValid(), "valid after leaving adaptive");
}

static void testReenterAdaptive() {
    Cache c(3, Mode::FIFO);
    c.setAdaptive();
    getAll(c, lruSeq(60));
    c.setMode(Mode::FIFO);
    c.setAdaptive();
    check(c.windowSize() == 0 && c.untilEval() == WINDOW_SIZE && c.evaluations() == 0,
          "re-entering adaptive starts with a clean window and schedule");
    getAll(c, lruSeq(99));
    check(c.evaluations() == 0, "no evaluation until 100 new GETs after re-entry");
    getKey(c, "h");
    check(c.evaluations() == 1, "first evaluation 100 GETs after re-entry");

    Cache d(3, Mode::FIFO);
    d.setAdaptive();
    getAll(d, lruSeq(100));
    d.setMode(d.mode());
    d.setAdaptive();
    check(d.windowSize() == 0 && d.evaluations() == 0 &&
              d.shadow(Mode::FIFO)->size() == 0 && d.shadow(Mode::LRU)->hits() == 0,
          "re-entry clears window and shadow state");
    check(d.mode() == Mode::LRU && d.switches() == 1,
          "policy and switch counter kept on re-entry");
}

static void testClearAdaptive() {
    Cache c(3, Mode::FIFO);
    c.put("h", "1");
    c.setAdaptive();
    getAll(c, lruSeq(130));
    check(c.mode() == Mode::LRU && c.switches() == 1 && c.evaluations() == 2,
          "adaptive state before clear");
    c.clear();
    check(c.adaptive() && c.mode() == Mode::LRU, "clear keeps adaptive mode and policy");
    check(c.capacity() == 3, "clear keeps capacity");
    check(c.windowSize() == 0 && c.untilEval() == WINDOW_SIZE && c.evaluations() == 0,
          "clear resets window and schedule");
    check(c.shadow(Mode::FIFO)->size() == 0 && c.shadow(Mode::LRU)->size() == 0 &&
              c.shadow(Mode::FIFO)->hits() == 0 && c.shadow(Mode::LRU)->hits() == 0,
          "clear empties both shadow caches and their statistics");
    check(c.switches() == 1, "clear keeps the policy-switch counter");
    check(c.hits() == 0 && c.misses() == 0 && c.evictions() == 0 && c.size() == 0,
          "clear resets main statistics");
    getAll(c, lruSeq(99));
    check(c.evaluations() == 0, "no evaluation before 100 GETs after clear");
    getKey(c, "h");
    check(c.evaluations() == 1 && c.isValid(), "first evaluation 100 GETs after clear");
}

static void testCreateResetsAdaptive() {
    std::unique_ptr<Cache> c(new Cache(3, Mode::FIFO));
    c->setAdaptive();
    getAll(*c, lruSeq(130));
    check(c->switches() == 1 && c->evaluations() == 2 && c->windowSize() == 100,
          "adaptive state exists before CREATE");
    c.reset(new Cache(3, Mode::FIFO));
    check(!c->adaptive() && c->windowSize() == 0 && c->switches() == 0 &&
              c->evaluations() == 0 && c->untilEval() == WINDOW_SIZE,
          "CREATE resets adaptive state");
    check(c->shadow(Mode::FIFO) == nullptr && c->shadow(Mode::LRU) == nullptr,
          "CREATE leaves no shadow state");
    check(c->hits() == 0 && c->misses() == 0 && c->evictions() == 0,
          "CREATE resets main statistics");
    c->setAdaptive();
    getAll(*c, lruSeq(99));
    check(c->evaluations() == 0, "schedule restarts after CREATE");
}

static void testAdaptiveStress() {
    Cache c(4, Mode::FIFO);
    c.setAdaptive();
    bool ok = true;
    for (int i = 0; i < 1500; i++) {
        std::string k = "k" + std::to_string((i * 7 + i / 3) % 9);
        int op = i % 11;
        if (op < 3) {
            c.put(k, "v");
        } else if (op < 9) {
            getKey(c, k);
        } else if (op == 9) {
            c.remove(k);
        } else if (i % 97 == 10) {
            c.clear();
        } else if (i % 53 == 10) {
            c.setMode(c.mode() == Mode::FIFO ? Mode::LRU : Mode::FIFO);
            c.setAdaptive();
        }
        if (!c.isValid() || c.size() > c.capacity() || c.windowSize() > WINDOW_SIZE) {
            ok = false;
        }
    }
    check(ok, "invariants hold in a long adaptive mixed run");
}

static std::vector<std::string> keysOf(const std::vector<Request>& reqs) {
    std::vector<std::string> out;
    for (const auto& r : reqs) {
        out.push_back(r.key);
    }
    return out;
}

static bool allGet(const std::vector<Request>& reqs) {
    for (const auto& r : reqs) {
        if (r.op != Op::GET || !r.value.empty()) {
            return false;
        }
    }
    return true;
}

static bool inGroup(const std::string& key, const std::string& prefix, int size) {
    for (int i = 1; i <= size; i++) {
        if (key == prefix + std::to_string(i)) {
            return true;
        }
    }
    return false;
}

static bool runSeed(Generator& gen, const std::string& args) {
    std::istringstream in(args);
    std::ostringstream out;
    return seedCommand(in, gen, out);
}

static bool runWorkload(Generator& gen, Workload& work, const std::string& args) {
    std::istringstream in(args);
    std::ostringstream out;
    return workloadCommand(in, gen, work, out);
}

static std::string runReplay(Cache* c, const Workload& work, const std::string& args, bool& ok) {
    std::istringstream in(args);
    std::ostringstream out;
    ok = replayCommand(in, c, work, out);
    return out.str();
}

static std::string snapshot(const Cache& c) {
    std::ostringstream out;
    out << c.hits() << " " << c.misses() << " " << c.evictions() << " "
        << c.evaluations() << " " << c.modeName() << " " << c.adaptive();
    for (const auto& e : c.entries()) {
        out << " " << e.first << "=" << e.second;
    }
    if (c.shadow(Mode::FIFO) != nullptr) {
        out << " " << c.shadow(Mode::FIFO)->hits() << " " << c.shadow(Mode::LRU)->hits();
    }
    return out.str();
}

static std::vector<Request> getRequests(const std::vector<std::string>& seq) {
    std::vector<Request> out;
    for (const auto& k : seq) {
        out.push_back({Op::GET, k, ""});
    }
    return out;
}

static void testSeed() {
    Generator g;
    check(g.seed() == DEFAULT_SEED, "default seed is used before SEED");
    check(runSeed(g, "123") && g.seed() == 123, "valid seed is accepted");
    check(runSeed(g, "-7") && g.seed() == -7, "negative integer seed is accepted");
    g.setSeed(5);
    bool rejected = !runSeed(g, "") && !runSeed(g, "abc") && !runSeed(g, "12x") &&
                    !runSeed(g, "1.5") && !runSeed(g, "99999999999") && !runSeed(g, "1 2");
    check(rejected && g.seed() == 5, "invalid seed is rejected and seed is kept");

    g.setSeed(100);
    auto first = keysOf(g.hotSet(200, 8));
    check(keysOf(g.hotSet(200, 8)) == first, "same seed gives the same HOTSET sequence");
    Generator other;
    other.setSeed(100);
    check(keysOf(other.hotSet(200, 8)) == first, "another generator with the same seed matches");
    g.setSeed(101);
    check(keysOf(g.hotSet(200, 8)) != first, "a different seed gives a different sequence");
    g.setSeed(100);
    check(keysOf(g.hotSet(200, 8)) == first, "resetting the seed reproduces the sequence");
}

static void testHotSet() {
    Generator g;
    auto reqs = g.hotSet(500, 4);
    check(reqs.size() == 500 && allGet(reqs), "HOTSET generates the requested GETs");
    bool inside = true;
    std::vector<int> seen(4, 0);
    for (const auto& r : reqs) {
        inside = inside && inGroup(r.key, "HOT_", 4);
        for (int i = 0; i < 4; i++) {
            if (r.key == "HOT_" + std::to_string(i + 1)) {
                seen[i]++;
            }
        }
    }
    check(inside, "HOTSET keys belong to the hot set");
    check(seen[0] > 0 && seen[1] > 0 && seen[2] > 0 && seen[3] > 0, "every hot key is used");
    check(keysOf(g.hotSet(500, 4)) == keysOf(reqs), "HOTSET sequence is reproducible");
    Workload w;
    check(runWorkload(g, w, "hotset 20 3") && w.requests.size() == 20 && w.type == "HOTSET",
          "WORKLOAD HOTSET command stores the workload");
    auto kept = keysOf(w.requests);
    bool rejected = true;
    for (const char* bad : {"HOTSET", "HOTSET 10", "HOTSET 0 4", "HOTSET -1 4", "HOTSET 10 0",
                            "HOTSET 10 -2", "HOTSET x 4", "HOTSET 10 4.5", "HOTSET 10 4 9",
                            "HOTSET 2000000000 4"}) {
        rejected = rejected && !runWorkload(g, w, bad);
    }
    check(rejected, "invalid HOTSET parameters are rejected");
    check(!runWorkload(g, w, "") && !runWorkload(g, w, "ZIPF 10"),
          "missing or unsupported workload type is rejected");
    check(keysOf(w.requests) == kept && w.type == "HOTSET",
          "invalid commands keep the stored workload");
}

static void testScan() {
    Generator g;
    auto reqs = g.scan(500);
    check(reqs.size() == 500 && allGet(reqs), "SCAN generates the requested GETs");
    auto k = keysOf(reqs);
    std::set<std::string> unique(k.begin(), k.end());
    check(unique.size() == 500, "SCAN keys are unique");
    bool ordered = true;
    for (int i = 0; i < 500; i++) {
        ordered = ordered && k[i] == "SCAN_" + std::to_string(i + 1);
    }
    check(ordered, "SCAN keys are in sequential order");
    Workload w;
    check(runWorkload(g, w, "SCAN 30") && w.requests.size() == 30, "WORKLOAD SCAN command works");
    bool rejected = true;
    for (const char* bad : {"SCAN", "SCAN 0", "SCAN -3", "SCAN ten", "SCAN 10 2"}) {
        rejected = rejected && !runWorkload(g, w, bad);
    }
    check(rejected, "invalid SCAN parameters are rejected");
}

static void testChanging() {
    Generator g;
    auto reqs = g.changing(450, 100, 4);
    check(reqs.size() == 450 && allGet(reqs), "CHANGING generates the requested GETs");
    bool a = true;
    bool b = true;
    bool alternate = true;
    bool tail = true;
    for (int i = 0; i < 450; i++) {
        const std::string prefix = (i / 100) % 2 == 0 ? "GROUP_A_" : "GROUP_B_";
        bool ok = inGroup(reqs[i].key, prefix, 4);
        if (i < 100) {
            a = a && ok;
        } else if (i < 200) {
            b = b && ok;
        } else if (i < 400) {
            alternate = alternate && ok;
        } else {
            tail = tail && ok;
        }
    }
    check(a, "first phase uses group A");
    check(b, "second phase uses group B");
    check(alternate, "groups alternate across later phases");
    check(tail, "incomplete final phase uses the correct group");
    check(keysOf(g.changing(450, 100, 4)) == keysOf(reqs), "CHANGING sequence is reproducible");
    auto one = g.changing(5, 1, 1);
    std::vector<std::string> expect = {"GROUP_A_1", "GROUP_B_1", "GROUP_A_1", "GROUP_B_1", "GROUP_A_1"};
    check(keysOf(one) == expect, "phase length one alternates every request");
    Workload w;
    check(runWorkload(g, w, "CHANGING 50 10 2") && w.requests.size() == 50,
          "WORKLOAD CHANGING command works");
    bool rejected = true;
    for (const char* bad : {"CHANGING", "CHANGING 10", "CHANGING 10 5", "CHANGING 0 5 2",
                            "CHANGING 10 0 2", "CHANGING 10 -1 2", "CHANGING 10 5 0",
                            "CHANGING 10 a 2", "CHANGING 10 5 2 1"}) {
        rejected = rejected && !runWorkload(g, w, bad);
    }
    check(rejected, "invalid CHANGING parameters are rejected");
}

static void testReplayOrder() {
    std::vector<Request> reqs = {{Op::PUT, "a", "1"}, {Op::PUT, "b", "2"}, {Op::GET, "a", ""},
                                 {Op::GET, "c", ""}, {Op::REMOVE, "b", ""}, {Op::PUT, "d", "4"}};
    Cache c(10, Mode::LRU);
    ReplayResult r = replayWorkload(c, reqs);
    std::vector<std::string> expect = {"d", "c", "a"};
    check(r.executed == 6 && keyList(&c) == expect && c.hits() == 1 && c.misses() == 1,
          "replay executes the stored sequence in order");
    std::string v;
    check(c.get("c", v) && v == "data_c", "replay GET miss inserts a placeholder value");
}

static void testReplayRejected() {
    Generator g;
    Workload w;
    Cache c(3);
    c.put("old", "1");
    bool ok = true;
    runReplay(&c, w, "", ok);
    check(!ok && c.contains("old"), "replay without a workload is rejected");
    runWorkload(g, w, "SCAN 5");
    runReplay(nullptr, w, "", ok);
    check(!ok, "replay before CREATE is rejected");
    runReplay(&c, w, "now", ok);
    check(!ok && c.contains("old"), "replay with extra arguments is rejected");
}

static void testReplayReset() {
    Cache c(3, Mode::LRU);
    c.put("old", "1");
    std::string v;
    c.get("old", v);
    c.get("zz", v);
    replayWorkload(c, getRequests({"x", "x"}));
    check(!c.contains("old") && c.size() == 1, "replay clears old entries");
    check(c.hits() == 1 && c.misses() == 1 && c.evictions() == 0, "replay resets statistics");
    check(c.capacity() == 3 && c.mode() == Mode::LRU && !c.adaptive(),
          "replay keeps capacity and mode");
}

static void testReplayFifoLru() {
    auto seq = getRequests({"a", "b", "c", "a", "d", "a"});
    Cache f(3, Mode::FIFO);
    replayWorkload(f, seq);
    check(f.hits() == 1 && f.misses() == 5 && f.evictions() == 2 && keys(f) == "cda",
          "replay works in FIFO mode");
    Cache l(3, Mode::LRU);
    replayWorkload(l, seq);
    check(l.hits() == 2 && l.misses() == 4 && l.evictions() == 1 && keys(l) == "adc",
          "replay works in LRU mode");
    Generator g;
    Cache s(10, Mode::LRU);
    replayWorkload(s, g.scan(500));
    check(s.hits() == 0 && s.misses() == 500 && s.evictions() == 490 && s.size() == 10,
          "SCAN larger than capacity never hits");
    Cache h(4, Mode::FIFO);
    replayWorkload(h, g.hotSet(500, 4));
    check(h.hits() == 496 && h.misses() == 4 && h.evictions() == 0,
          "hot set that fits only misses on first loads");
}

static void testReplayAdaptive() {
    Cache c(3, Mode::FIFO);
    c.setAdaptive();
    auto seq = lruSeq(150);
    ReplayResult r = replayWorkload(c, getRequests(seq));
    check(c.adaptive() && c.mode() == Mode::LRU && r.switches == 1 && c.evaluations() == 3,
          "replay works in Adaptive mode and switches policy");
    check(c.windowKeys() == lastN(seq, 100), "replay GETs enter the rolling window, PUTs do not");
    check(c.hits() + c.misses() == 150, "shadow statistics stay separate during replay");

    std::vector<int> counts = {99, 100, 124, 125, 149, 150};
    std::vector<int> expect = {0, 1, 1, 2, 2, 3};
    bool ok = true;
    for (size_t i = 0; i < counts.size(); i++) {
        replayWorkload(c, getRequests(distinctSeq(counts[i], 0)));
        ok = ok && c.evaluations() == expect[i];
    }
    check(ok, "evaluations happen at 100, 125 and 150 during replay");
}

static void testReplayRepeat() {
    Generator g;
    auto reqs = g.changing(500, 100, 5);
    for (int m = 0; m < 3; m++) {
        Cache c(3, m == 1 ? Mode::LRU : Mode::FIFO);
        if (m == 2) {
            c.setAdaptive();
        }
        ReplayResult a = replayWorkload(c, reqs);
        std::string first = snapshot(c);
        ReplayResult b = replayWorkload(c, reqs);
        check(snapshot(c) == first && a.switches == b.switches && a.executed == b.executed,
              "repeated replay gives identical results, case " + std::to_string(m + 1));
    }
    Cache d(3, Mode::FIFO);
    d.setAdaptive();
    auto seq = getRequests(lruSeq(130));
    ReplayResult a = replayWorkload(d, seq);
    std::string first = snapshot(d);
    ReplayResult b = replayWorkload(d, seq);
    check(a.switches == 1 && b.switches == 1 && snapshot(d) == first,
          "adaptive replay restarts from the starting policy");
    check(d.switches() == 2, "switch counter is not reset by replay");
}

static void testInteractiveGet() {
    Cache c(3);
    std::string v;
    replayWorkload(c, getRequests({"a"}));
    check(c.contains("a"), "replay GET miss is followed by insertion");
    check(!c.get("new", v) && !c.contains("new") && c.size() == 1,
          "normal GET still does not insert");
}

static Workload makeWork(const std::string& type, const std::vector<Request>& reqs) {
    Workload w;
    w.type = type;
    w.params = "test";
    w.seed = 1;
    w.requests = reqs;
    return w;
}

static std::string runCompare(const Cache* c, const Workload& work, const std::string& args, bool& ok) {
    std::istringstream in(args);
    std::ostringstream out;
    ok = compareCommand(in, c, work, out);
    return out.str();
}

static PolicyResult manualRun(Cache& c, const std::vector<Request>& reqs) {
    int executed = 0;
    for (const Request& r : reqs) {
        if (r.op == Op::GET) {
            std::string v;
            if (!c.get(r.key, v)) {
                c.put(r.key, "data_" + r.key);
            }
        } else if (r.op == Op::PUT) {
            c.put(r.key, r.value);
        } else {
            c.remove(r.key);
        }
        executed++;
    }
    return {c.hits(), c.misses(), c.evictions(), executed};
}

static PolicyResult simulate(int cap, const std::vector<Request>& reqs, bool lru) {
    std::vector<std::string> items;
    int hits = 0, misses = 0, evictions = 0;
    auto find = [&](const std::string& k) {
        for (size_t i = 0; i < items.size(); i++) {
            if (items[i] == k) {
                return static_cast<int>(i);
            }
        }
        return -1;
    };
    auto insert = [&](const std::string& k) {
        if (static_cast<int>(items.size()) >= cap) {
            items.erase(items.begin());
            evictions++;
        }
        items.push_back(k);
    };
    for (const Request& r : reqs) {
        int at = find(r.key);
        if (r.op == Op::GET) {
            if (at >= 0) {
                hits++;
                if (lru) {
                    items.erase(items.begin() + at);
                    items.push_back(r.key);
                }
            } else {
                misses++;
                insert(r.key);
            }
        } else if (r.op == Op::PUT) {
            if (at >= 0) {
                if (lru) {
                    items.erase(items.begin() + at);
                    items.push_back(r.key);
                }
            } else {
                insert(r.key);
            }
        } else if (at >= 0) {
            items.erase(items.begin() + at);
        }
    }
    return {hits, misses, evictions, static_cast<int>(reqs.size())};
}

static bool same(const PolicyResult& a, const PolicyResult& b) {
    return a.hits == b.hits && a.misses == b.misses && a.evictions == b.evictions &&
           a.executed == b.executed;
}

static bool is(const PolicyResult& r, int hits, int misses, int evictions) {
    return r.hits == hits && r.misses == misses && r.evictions == evictions;
}

static std::vector<Request> mixedRequests() {
    return {{Op::GET, "a", ""}, {Op::GET, "b", ""}, {Op::PUT, "a", "X"},
            {Op::REMOVE, "b", ""}, {Op::GET, "b", ""}, {Op::GET, "a", ""},
            {Op::GET, "c", ""}, {Op::GET, "b", ""}};
}

static std::string mainState(const Cache& c) {
    std::ostringstream out;
    out << snapshot(c) << " | " << c.size() << " " << c.windowSize() << " "
        << c.untilEval() << " " << c.switches() << " " << c.capacity();
    for (const auto& k : c.windowKeys()) {
        out << " " << k;
    }
    return out.str();
}

static void testCompareRejected() {
    Workload w = makeWork("TEST", getRequests({"a", "b"}));
    bool ok = true;
    std::string text = runCompare(nullptr, w, "", ok);
    check(!ok && text.find("COMPARISON REPORT") == std::string::npos,
          "compare without a cache is rejected");
    Cache c(3);
    c.put("old", "1");
    Workload empty;
    text = runCompare(&c, empty, "", ok);
    check(!ok && text.find("COMPARISON REPORT") == std::string::npos && c.contains("old"),
          "compare without a workload is rejected");
    text = runCompare(&c, w, "now", ok);
    check(!ok && text == "Usage: COMPARE\n", "compare with extra arguments is rejected");
    text = runCompare(nullptr, empty, "x y", ok);
    check(!ok && text == "Usage: COMPARE\n", "extra arguments are rejected before other checks");
    check(c.size() == 1 && c.hits() == 0 && c.misses() == 0, "rejected compare leaves the cache alone");
}

static void testCompareSameInput() {
    auto reqs = mixedRequests();
    CompareResult r = compareWorkload(2, reqs);
    check(r.fifo.executed == 8 && r.lru.executed == 8 && r.adaptive.executed == 8,
          "all three policies execute every request");
    check(r.fifo.hits + r.fifo.misses == 6 && r.lru.hits + r.lru.misses == 6 &&
          r.adaptive.hits + r.adaptive.misses == 6,
          "all three policies see the same number of GET requests");
    Cache f(2, Mode::FIFO);
    Cache l(2, Mode::LRU);
    Cache a(2, Mode::FIFO);
    a.setAdaptive();
    check(same(r.fifo, manualRun(f, reqs)) && same(r.lru, manualRun(l, reqs)) &&
          same(r.adaptive, manualRun(a, reqs)),
          "compare matches manual runs of the same sequence on fresh caches");
    check(same(r.fifo, simulate(2, reqs, false)) && same(r.lru, simulate(2, reqs, true)),
          "compare matches an independent FIFO and LRU simulation");
    Generator g;
    auto big = g.changing(400, 50, 5);
    CompareResult b = compareWorkload(3, big);
    check(b.fifo.hits + b.fifo.misses == 400 && b.lru.hits + b.lru.misses == 400 &&
          b.adaptive.hits + b.adaptive.misses == 400,
          "every generated GET is counted once in every policy");
}

static void testCompareFreshState() {
    Generator g;
    auto reqs = g.hotSet(300, 6);
    Cache main(4, Mode::LRU);
    main.setAdaptive();
    replayWorkload(main, reqs);
    CompareResult r = compareWorkload(main.capacity(), reqs);
    Cache f(4, Mode::FIFO);
    Cache l(4, Mode::LRU);
    Cache a(4, Mode::FIFO);
    a.setAdaptive();
    check(same(r.fifo, manualRun(f, reqs)) && same(r.lru, manualRun(l, reqs)) &&
          same(r.adaptive, manualRun(a, reqs)),
          "compare starts from empty caches with zero statistics at the main capacity");
    CompareResult other = compareWorkload(5, reqs);
    check(!same(other.fifo, r.fifo) || !same(other.lru, r.lru),
          "a different capacity gives different results");
    std::istringstream in("");
    std::ostringstream out;
    compareCommand(in, &main, makeWork("HOTSET", reqs), out);
    check(out.str().find("Capacity: 4\n") != std::string::npos, "report uses the main cache capacity");
}

static void testCompareFifo() {
    auto reqs = getRequests({"a", "b", "c", "a", "d", "a"});
    CompareResult r = compareWorkload(3, reqs);
    check(is(r.fifo, 1, 5, 2), "compare FIFO result is correct for a known sequence");
    check(is(compareWorkload(2, mixedRequests()).fifo, 2, 4, 1),
          "compare FIFO result is correct with PUT and REMOVE requests");
}

static void testCompareLru() {
    auto reqs = getRequests({"a", "b", "c", "a", "d", "a"});
    CompareResult r = compareWorkload(3, reqs);
    check(is(r.lru, 2, 4, 1), "compare LRU result is correct for a known sequence");
    check(is(compareWorkload(2, mixedRequests()).lru, 1, 5, 2),
          "compare LRU result is correct with PUT and REMOVE requests");
}

static void testCompareAdaptive() {
    auto reqs = getRequests({"a", "b", "c", "a", "d", "a"});
    CompareResult r = compareWorkload(3, reqs);
    check(is(r.adaptive, 1, 5, 2) && r.evaluations == 0 && r.switches == 0 &&
          r.finalMode == Mode::FIFO,
          "adaptive starts as FIFO and matches FIFO before the first evaluation");
    check(is(compareWorkload(2, mixedRequests()).adaptive, 2, 4, 1),
          "compare adaptive result is correct with PUT and REMOVE requests");
    auto seq = getRequests(lruSeq(150));
    CompareResult s = compareWorkload(3, seq);
    Cache a(3, Mode::FIFO);
    a.setAdaptive();
    PolicyResult manual = manualRun(a, seq);
    check(same(s.adaptive, manual), "adaptive compare result matches a manual adaptive run");
    check(s.evaluations == 3 && s.switches == 1 && s.finalMode == Mode::LRU,
          "adaptive evaluations, switches and final policy are correct");
    check(s.evaluations == a.evaluations() && s.switches == a.switches(),
          "adaptive statistics come from the real adaptive cache");
    CompareResult scan = compareWorkload(5, getRequests(distinctSeq(99, 0)));
    check(scan.evaluations == 0 && scan.switches == 0, "no evaluation before 100 GET requests");
    CompareResult exact = compareWorkload(5, getRequests(distinctSeq(100, 0)));
    check(exact.evaluations == 1 && exact.switches == 0, "first evaluation at GET 100, equal hits keep FIFO");
}

static void testCompareCalculations() {
    check(rateText(1, 5) == "16.67%" && rateText(3, 1) == "75.00%" && rateText(5, 0) == "100.00%",
          "hit rate is calculated from hits and misses");
    check(rateText(0, 0) == "N/A" && rateText(0, 4) == "0.00%", "hit rate handles zero requests safely");
    auto reqs = getRequests({"a", "b", "c", "a", "d", "a"});
    bool ok = true;
    Cache three(3);
    std::string text = runCompare(&three, makeWork("TEST", reqs), "", ok);
    std::istringstream in(text);
    std::string line;
    bool fifoRow = false, lruRow = false, adaptiveRow = false;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        std::string name, hits, misses, rate, evictions;
        row >> name >> hits >> misses >> rate >> evictions;
        if (name == "FIFO") {
            fifoRow = hits == "1" && misses == "5" && rate == "16.67%" && evictions == "2";
        } else if (name == "LRU") {
            lruRow = hits == "2" && misses == "4" && rate == "33.33%" && evictions == "1";
        } else if (name == "ADAPTIVE") {
            adaptiveRow = hits == "1" && misses == "5" && rate == "16.67%" && evictions == "2";
        }
    }
    check(fifoRow && lruRow && adaptiveRow, "report rows show the real hits, misses, hit rate and evictions");
    CompareResult puts = compareWorkload(2, {{Op::PUT, "a", "1"}, {Op::PUT, "b", "2"}, {Op::PUT, "c", "3"}});
    check(is(puts.fifo, 0, 0, 1) && is(puts.lru, 0, 0, 1) && is(puts.adaptive, 0, 0, 1),
          "workload without GET has zero hits and misses");
    std::istringstream in2("");
    std::ostringstream out2;
    Cache c(2);
    compareCommand(in2, &c, makeWork("PUTS", {{Op::PUT, "a", "1"}}), out2);
    check(out2.str().find("N/A") != std::string::npos, "report shows N/A when there are no GET requests");
}

static void testCompareRepeat() {
    Generator g;
    for (int m = 0; m < 3; m++) {
        auto reqs = m == 0 ? g.hotSet(300, 8) : (m == 1 ? g.scan(300) : g.changing(500, 100, 5));
        Workload w = makeWork("TEST", reqs);
        Cache c(3);
        bool ok1 = true, ok2 = true;
        std::string first = runCompare(&c, w, "", ok1);
        std::string second = runCompare(&c, w, "", ok2);
        CompareResult a = compareWorkload(3, reqs);
        CompareResult b = compareWorkload(3, reqs);
        check(ok1 && ok2 && first == second && same(a.adaptive, b.adaptive) &&
              a.switches == b.switches && a.evaluations == b.evaluations,
              "repeated compare gives identical results, case " + std::to_string(m + 1));
    }
}

static void testCompareKeepsMainCache() {
    Generator g;
    auto reqs = g.changing(400, 100, 4);
    Workload w = makeWork("CHANGING", reqs);
    for (int m = 0; m < 3; m++) {
        Cache c(4, m == 1 ? Mode::LRU : Mode::FIFO);
        if (m == 2) {
            c.setAdaptive();
            replayWorkload(c, getRequests(lruSeq(130)));
        }
        std::string v;
        c.put("x", "1");
        c.put("y", "2");
        c.get("x", v);
        c.get("zzz", v);
        std::string before = mainState(c);
        auto entries = c.entries();
        int hits = c.hits(), misses = c.misses(), evictions = c.evictions();
        bool ok = true;
        runCompare(&c, w, "", ok);
        runCompare(&c, w, "", ok);
        std::string suffix = ", case " + std::to_string(m + 1);
        check(ok && c.entries() == entries && c.size() == static_cast<int>(entries.size()),
              "compare does not change the main cache entries" + suffix);
        check(c.hits() == hits && c.misses() == misses && c.evictions() == evictions,
              "compare does not change the main cache statistics" + suffix);
        check(mainState(c) == before && c.isValid(),
              "compare does not change the main mode or adaptive state" + suffix);
        check(c.adaptive() == (m == 2), "compare keeps the adaptive flag" + suffix);
    }
    Cache p(3, Mode::LRU);
    p.setAdaptive();
    getAll(p, distinctSeq(40, 0));
    p.restartPolicy();
    std::vector<std::string> window = p.windowKeys();
    bool ok = true;
    runCompare(&p, w, "", ok);
    check(p.windowKeys() == window && p.windowSize() == 40 && p.untilEval() == 60 &&
          p.evaluations() == 0 && p.switches() == 0,
          "compare keeps a partly filled rolling window and schedule");
    Cache q(3, Mode::FIFO);
    q.setAdaptive();
    replayWorkload(q, getRequests(lruSeq(150)));
    int switches = q.switches();
    int evaluations = q.evaluations();
    Mode mode = q.mode();
    std::string state = mainState(q);
    runCompare(&q, w, "", ok);
    check(q.switches() == switches && q.evaluations() == evaluations && q.mode() == mode &&
          mainState(q) == state && switches > 0,
          "compare keeps the policy switch counter and active policy");
}

// ---------- Phase 8: ZIPF workload ----------

static std::vector<int> zipfCounts(const std::vector<Request>& reqs, int n) {
    std::vector<int> counts(n, 0);
    for (const Request& r : reqs) {
        counts[std::stoi(r.key.substr(5)) - 1]++;
    }
    return counts;
}

static double topShare(const std::vector<Request>& reqs, int n, int top) {
    std::vector<int> counts = zipfCounts(reqs, n);
    int sum = 0;
    for (int i = 0; i < top; i++) {
        sum += counts[i];
    }
    return static_cast<double>(sum) / reqs.size();
}

static void testZipfProbabilities() {
    std::vector<double> p = Generator::zipfProbabilities(3, 1.0);
    double total = 1.0 + 0.5 + 1.0 / 3.0;
    check(p.size() == 3 && std::fabs(p[0] - 1.0 / total) < 1e-12 &&
          std::fabs(p[1] - 0.5 / total) < 1e-12 && std::fabs(p[2] - (1.0 / 3.0) / total) < 1e-12,
          "zipf probabilities follow the formula for N=3, s=1");
    std::vector<double> q = Generator::zipfProbabilities(50, 1.3);
    double sum = 0;
    bool decreasing = true;
    for (size_t i = 0; i < q.size(); i++) {
        sum += q[i];
        if (i > 0 && q[i] >= q[i - 1]) {
            decreasing = false;
        }
    }
    check(std::fabs(sum - 1.0) < 1e-9 && decreasing,
          "zipf probabilities sum to 1 and decrease with the rank");
    std::vector<double> u = Generator::zipfProbabilities(8, 0.0);
    bool equal = true;
    for (double v : u) {
        equal = equal && std::fabs(v - 0.125) < 1e-12;
    }
    check(equal, "s = 0 gives equal probabilities");
    std::vector<double> small = Generator::zipfProbabilities(100, 0.5);
    std::vector<double> big = Generator::zipfProbabilities(100, 2.0);
    check(big[0] > small[0] && big[99] < small[99], "larger s gives rank 1 more probability");
}

static void testZipfReproducible() {
    Generator g;
    g.setSeed(42);
    auto a = g.zipf(2000, 50, 1.2);
    auto b = g.zipf(2000, 50, 1.2);
    check(a.size() == 2000 && keysOf(a) == keysOf(b), "ZIPF same seed and parameters give the same sequence");
    Generator h;
    h.setSeed(42);
    check(keysOf(h.zipf(2000, 50, 1.2)) == keysOf(a), "ZIPF same seed in a new generator gives the same sequence");
    h.setSeed(7);
    check(keysOf(h.zipf(2000, 50, 1.2)) != keysOf(a), "ZIPF different seed gives a different sequence");
    check(keysOf(g.zipf(2000, 50, 1.5)) != keysOf(a), "ZIPF different s gives a different sequence");
    bool inside = true;
    bool gets = true;
    for (const Request& r : a) {
        int rank = std::stoi(r.key.substr(5));
        inside = inside && r.key.rfind("ZIPF_", 0) == 0 && rank >= 1 && rank <= 50;
        gets = gets && r.op == Op::GET;
    }
    check(inside && gets, "ZIPF requests are GETs on keys ZIPF_1 to ZIPF_N");
}

static void testZipfUniform() {
    Generator g;
    g.setSeed(42);
    auto reqs = g.zipf(20000, 10, 0.0);
    std::vector<int> counts = zipfCounts(reqs, 10);
    bool close = true;
    for (int c : counts) {
        close = close && c > 1600 && c < 2400;
    }
    check(close, "ZIPF with s = 0 selects all keys about equally");
    auto one = g.zipf(100, 1, 2.0);
    bool same = true;
    for (const Request& r : one) {
        same = same && r.key == "ZIPF_1";
    }
    check(same, "ZIPF with N = 1 always selects the only key");
}

static void testZipfConcentration() {
    Generator g;
    g.setSeed(42);
    double s0 = topShare(g.zipf(20000, 100, 0.0), 100, 10);
    double s05 = topShare(g.zipf(20000, 100, 0.5), 100, 10);
    double s1 = topShare(g.zipf(20000, 100, 1.0), 100, 10);
    double s2 = topShare(g.zipf(20000, 100, 2.0), 100, 10);
    check(s0 < s05 && s05 < s1 && s1 < s2, "larger s puts more requests on the 10 most popular keys");
    check(s0 > 0.07 && s0 < 0.13 && s2 > 0.9, "top 10 share is near the expected value for s = 0 and s = 2");
    auto reqs = g.zipf(20000, 100, 1.2);
    double expected = Generator::zipfProbabilities(100, 1.2)[0];
    double measured = static_cast<double>(zipfCounts(reqs, 100)[0]) / 20000.0;
    check(std::fabs(measured - expected) < 0.02, "rank 1 share is close to its probability");
    std::vector<int> counts = zipfCounts(reqs, 100);
    check(counts[0] > counts[9] && counts[9] > counts[99], "popular ranks are requested more than rare ranks");
}

static void testZipfCommand() {
    Generator g;
    g.setSeed(11);
    Workload w;
    std::istringstream in("zipf 100 500 1.2");
    std::ostringstream out;
    bool ok = workloadCommand(in, g, w, out);
    std::string text = out.str();
    check(ok && w.type == "ZIPF" && w.requests.size() == 500 && w.seed == 11 &&
          w.params == "N=100, count=500, s=1.2", "WORKLOAD ZIPF stores type, parameters and seed");
    check(text.find("Workload generated: ZIPF") != std::string::npos &&
          text.find("Seed:       11") != std::string::npos &&
          text.find("N=100, count=500, s=1.2") != std::string::npos &&
          text.find("First 10:") != std::string::npos && text.find("Rank 1 key") != std::string::npos,
          "WORKLOAD ZIPF shows type, parameters, seed, count and preview");
    auto kept = keysOf(w.requests);
    bool rejected = true;
    for (const char* bad : {"ZIPF", "ZIPF 100", "ZIPF 100 500", "ZIPF 0 500 1", "ZIPF 100 0 1",
                            "ZIPF -5 500 1", "ZIPF 100 -5 1", "ZIPF 100 500 -0.5", "ZIPF 100 500 -1",
                            "ZIPF 100 500 abc", "ZIPF 100 500 nan", "ZIPF 100 500 inf",
                            "ZIPF 100 500 1e3", "ZIPF 100 500 1.2.3", "ZIPF 100 500 .", "ZIPF 100 500 11",
                            "ZIPF 100 500 1 9", "ZIPF 1000001 500 1", "ZIPF 100 1000001 1",
                            "ZIPF 10.5 500 1", "ZIPF x 500 1", "ZIPF 100 500 99999999999999999999"}) {
        rejected = rejected && !runWorkload(g, w, bad);
    }
    check(rejected, "invalid ZIPF parameters are rejected");
    check(keysOf(w.requests) == kept && w.type == "ZIPF", "invalid ZIPF commands keep the stored workload");
    check(runWorkload(g, w, "ZIPF 5 20 0") && runWorkload(g, w, "ZIPF 5 20 10") &&
          runWorkload(g, w, "ZIPF 5 20 0.75"), "ZIPF accepts s = 0, s = 10 and decimal values");
    check(runWorkload(g, w, "HOTSET 20 3") && w.type == "HOTSET", "HOTSET still works after ZIPF");
}

static void testZipfWithPolicies() {
    Generator g;
    g.setSeed(42);
    auto reqs = g.zipf(3000, 40, 1.1);
    for (int m = 0; m < 3; m++) {
        Cache c(8, m == 1 ? Mode::LRU : Mode::FIFO);
        if (m == 2) {
            c.setAdaptive();
        }
        ReplayResult r = replayWorkload(c, reqs);
        check(r.executed == 3000 && c.hits() + c.misses() == 3000 && c.isValid() && c.size() <= 8,
              "ZIPF replay is consistent, policy " + std::to_string(m + 1));
        if (m == 2) {
            check(c.evaluations() > 0, "ZIPF requests reach Adaptive tracking");
        }
    }
    CompareResult r = compareWorkload(8, reqs);
    Cache lru(8, Mode::LRU);
    PolicyResult direct = runOne(lru, reqs);
    check(same(r.lru, direct) && r.fifo.hits + r.fifo.misses == 3000, "COMPARE on ZIPF matches a direct run");
    check(r.lru.hits >= r.fifo.hits, "LRU is not worse than FIFO on this skewed ZIPF workload");
}

static void testZipfReplay() {
    Generator g;
    g.setSeed(5);
    Workload w;
    runWorkload(g, w, "ZIPF 30 400 1.0");
    Cache c(6, Mode::LRU);
    c.put("old", "1");
    bool ok = false;
    std::string text = runReplay(&c, w, "", ok);
    check(ok && text.find("Replaying ZIPF") != std::string::npos &&
          text.find("Requests executed: 400") != std::string::npos && !c.contains("old"),
          "REPLAY works with a ZIPF workload");
    int hits = c.hits();
    runReplay(&c, w, "", ok);
    check(c.hits() == hits && c.hits() + c.misses() == 400, "REPLAY of ZIPF is repeatable");
    Cache fifo(6);
    runReplay(&fifo, w, "", ok);
    check(ok && fifo.hits() + fifo.misses() == 400, "REPLAY of ZIPF works with FIFO");
    Cache ad(6);
    ad.setAdaptive();
    text = runReplay(&ad, w, "", ok);
    check(ok && text.find("ADAPTIVE") != std::string::npos, "REPLAY of ZIPF works with Adaptive");
}

// ---------- Phase 8: experiment history, CSV, SWEEP ----------

static std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    bool quoted = false;
    for (size_t i = 0; i < line.size(); i++) {
        char c = line[i];
        if (quoted) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
                field += '"';
                i++;
            } else if (c == '"') {
                quoted = false;
            } else {
                field += c;
            }
        } else if (c == '"') {
            quoted = true;
        } else if (c == ',') {
            fields.push_back(field);
            field.clear();
        } else {
            field += c;
        }
    }
    fields.push_back(field);
    return fields;
}

static std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        lines.push_back(line);
    }
    return lines;
}

static std::string readFile(const std::string& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

static bool runSweep(const Workload& w, ExperimentHistory& h, const std::string& args) {
    std::istringstream in(args);
    std::ostringstream out;
    return sweepCommand(in, w, h, out);
}

static bool runExport(const ExperimentHistory& h, const std::string& args, std::string& text) {
    std::istringstream in(args);
    std::ostringstream out;
    bool ok = exportCommand(in, h, out);
    text = out.str();
    return ok;
}

static void recordCompare(ExperimentHistory& h, const Cache* c, const Workload& w) {
    std::istringstream in("");
    std::ostringstream out;
    compareCommand(in, c, w, out, &h);
}

static Workload hotWork(int count) {
    Generator g;
    g.setSeed(42);
    Workload w;
    w.type = "HOTSET";
    w.params = "count=" + std::to_string(count) + ", hotSize=6";
    w.seed = 42;
    w.requests = g.hotSet(count, 6);
    return w;
}

static void testCsvHeaderAndValues() {
    ExperimentHistory h;
    Workload w = makeWork("TEST", mixedRequests());
    CompareResult r = compareWorkload(2, w.requests);
    h.add("COMPARE", w.type, w.params, w.seed, 2, r);
    std::vector<std::string> lines = splitLines(historyToCsv(h));
    check(lines.size() == 4 && lines[0] == "algorithm,capacity,requests,hits,misses,hit_rate_percent,"
          "miss_rate_percent,evictions,policy_switches,experiment_id,source,workload,parameters,seed",
          "CSV has a header row and one row per algorithm");
    std::vector<std::string> head = splitCsvLine(lines[0]);
    bool columns = head.size() == 14;
    for (size_t i = 1; i < lines.size(); i++) {
        columns = columns && splitCsvLine(lines[i]).size() == 14;
    }
    check(columns, "every CSV row has the same number of columns as the header");
    std::vector<std::string> fifo = splitCsvLine(lines[1]);
    std::vector<std::string> lru = splitCsvLine(lines[2]);
    std::vector<std::string> ad = splitCsvLine(lines[3]);
    check(fifo[0] == "FIFO" && fifo[1] == "2" && fifo[2] == "8" && fifo[3] == "2" && fifo[4] == "4" &&
          fifo[5] == "33.33" && fifo[6] == "66.67" && fifo[7] == "1" && fifo[8] == "0",
          "CSV FIFO row matches the known result");
    check(lru[0] == "LRU" && lru[3] == "1" && lru[4] == "5" && lru[5] == "16.67" && lru[6] == "83.33" &&
          lru[7] == "2" && lru[8] == "0", "CSV LRU row matches the known result");
    check(ad[0] == "ADAPTIVE" && ad[3] == "2" && ad[4] == "4" && ad[7] == "1" &&
          ad[8] == std::to_string(r.switches), "CSV Adaptive row matches the known result");
    check(fifo[9] == "1" && fifo[10] == "COMPARE" && fifo[11] == "TEST" && fifo[12] == "test" &&
          fifo[13] == "1", "CSV rows describe the experiment");
    Workload zipf;
    Generator g;
    runWorkload(g, zipf, "ZIPF 20 300 1.2");
    ExperimentHistory z;
    z.add("COMPARE", zipf.type, zipf.params, zipf.seed, 4, compareWorkload(4, zipf.requests));
    std::vector<std::string> row = splitCsvLine(splitLines(historyToCsv(z))[1]);
    check(row.size() == 14 && row[12] == "N=20, count=300, s=1.2", "parameters with commas stay in one CSV field");
    check(csvField("plain") == "plain" && csvField("a,b") == "\"a,b\"" &&
          csvField("say \"hi\"") == "\"say \"\"hi\"\"\"", "CSV fields are quoted and escaped");
    ExperimentHistory empty;
    check(historyToCsv(empty) == CSV_HEADER + "\n", "empty history gives only the header");
    ExperimentHistory none;
    none.add("COMPARE", "X", "p", 1, 3, compareWorkload(3, {{Op::PUT, "a", "1"}}));
    std::vector<std::string> noGets = splitCsvLine(splitLines(historyToCsv(none))[1]);
    check(noGets[5] == "" && noGets[6] == "", "rates are empty when a workload has no GET requests");
}

static void testHistoryKeepsCompares() {
    ExperimentHistory h;
    Workload w = hotWork(300);
    Cache a(3, Mode::LRU), b(5);
    recordCompare(h, &a, w);
    recordCompare(h, &b, w);
    recordCompare(h, &a, w);
    check(h.records().size() == 9 && h.experiments() == 3, "every COMPARE adds three rows to the history");
    check(h.records()[0].id == 1 && h.records()[3].id == 2 && h.records()[6].id == 3,
          "experiment numbers increase with each COMPARE");
    check(h.records()[0].capacity == 3 && h.records()[3].capacity == 5, "history keeps the capacity of each run");
    CompareResult direct = compareWorkload(5, w.requests);
    check(h.records()[3].hits == direct.fifo.hits && h.records()[4].hits == direct.lru.hits &&
          h.records()[5].hits == direct.adaptive.hits && h.records()[5].switches == direct.switches,
          "history stores the real cache results");
    check(h.records()[0].switches == 0 && h.records()[1].switches == 0, "FIFO and LRU rows have 0 switches");
    std::istringstream in("");
    std::ostringstream out;
    compareCommand(in, &a, w, out, &h);
    check(out.str().find("Saved as experiment #4") != std::string::npos, "COMPARE reports the saved experiment");
    Workload empty;
    std::istringstream in2("");
    std::ostringstream out2;
    compareCommand(in2, &a, empty, out2, &h);
    std::istringstream in3("now");
    compareCommand(in3, &a, w, out2, &h);
    check(h.experiments() == 4, "rejected COMPARE commands record nothing");
    std::istringstream in4("");
    std::ostringstream out4;
    compareCommand(in4, &a, w, out4);
    check(out4.str().find("Saved as") == std::string::npos && h.experiments() == 4,
          "COMPARE without a history behaves as before");
}

static void testHistoryLimit() {
    ExperimentHistory h;
    CompareResult r = compareWorkload(2, mixedRequests());
    int added = 0;
    while (h.add("COMPARE", "T", "p", 1, 2, r) > 0) {
        added++;
    }
    check(added == static_cast<int>(MAX_HISTORY / 3) && h.records().size() <= MAX_HISTORY,
          "history stops growing at its limit");
    Workload w = hotWork(50);
    check(!runSweep(w, h, "1 3 1"), "SWEEP is rejected when the history has no room");
    Cache c(3);
    std::istringstream in("");
    std::ostringstream out;
    check(compareCommand(in, &c, w, out, &h) && out.str().find("history is full") != std::string::npos,
          "COMPARE still shows its report when the history is full");
}

static void testSweepRecords() {
    ExperimentHistory h;
    Workload w = hotWork(500);
    Cache c(4);
    recordCompare(h, &c, w);
    std::istringstream in("2 10 2");
    std::ostringstream out;
    bool ok = sweepCommand(in, w, h, out);
    check(ok && h.records().size() == 18 && h.experiments() == 6,
          "SWEEP records FIFO, LRU and Adaptive for every capacity");
    bool right = true;
    int capacity = 2;
    for (size_t i = 3; i < h.records().size(); i += 3) {
        CompareResult d = compareWorkload(capacity, w.requests);
        const auto& rec = h.records();
        right = right && rec[i].capacity == capacity && rec[i + 1].capacity == capacity &&
                rec[i + 2].capacity == capacity && rec[i].algorithm == "FIFO" &&
                rec[i + 1].algorithm == "LRU" && rec[i + 2].algorithm == "ADAPTIVE" &&
                rec[i].hits == d.fifo.hits && rec[i + 1].hits == d.lru.hits &&
                rec[i + 2].hits == d.adaptive.hits && rec[i + 2].switches == d.switches &&
                rec[i].source == "SWEEP" && rec[i].requests == 500;
        capacity += 2;
    }
    check(right && capacity == 12, "SWEEP rows equal separate runs with the same request sequence");
    check(h.records()[0].source == "COMPARE" && h.records()[0].capacity == 4,
          "SWEEP keeps the earlier COMPARE record");
    std::string text = out.str();
    check(text.find("CAPACITY SWEEP") != std::string::npos && text.find("Capacities: 5 (2 to 10, step 2)") != std::string::npos &&
          text.find("Your main cache was not changed.") != std::string::npos, "SWEEP prints a summary");
    ExperimentHistory h2;
    check(runSweep(w, h2, "10 10 5") && h2.records().size() == 3 && h2.records()[0].capacity == 10,
          "SWEEP with one capacity works");
    ExperimentHistory h3;
    check(runSweep(w, h3, "3 10 4") && h3.records().size() == 6 && h3.records()[3].capacity == 7,
          "SWEEP stops at the last capacity not above the maximum");
    ExperimentHistory h4;
    check(runSweep(w, h4, "1 2000000 1000000") == false && runSweep(w, h4, "1 1000000 999999") &&
          h4.records().size() == 6, "SWEEP handles very large steps without overflow");
    ExperimentHistory h5;
    check(runSweep(w, h5, "2 10 2") && runSweep(w, h5, "2 10 2") && h5.records().size() == 30 &&
          h5.records()[0].hits == h5.records()[15].hits, "running SWEEP twice repeats the same results");
}

static void testSweepRejected() {
    ExperimentHistory h;
    Workload w = hotWork(100);
    bool rejected = true;
    for (const char* bad : {"", "5", "5 10", "0 10 1", "-1 10 1", "5 3 1", "1 10 0", "1 10 -1", "a b c",
                            "1 10 x", "1.5 10 1", "1 10 1 1", "1 2000000 1000000", "1 1000 1",
                            "1 51 1", "2147483648 5 1"}) {
        rejected = rejected && !runSweep(w, h, bad);
    }
    check(rejected && h.records().empty(), "invalid SWEEP parameters are rejected and record nothing");
    Workload empty;
    check(!runSweep(empty, h, "1 5 1") && h.records().empty(), "SWEEP without a workload is rejected");
    check(runSweep(w, h, "1 50 1") && h.records().size() == 150, "SWEEP accepts the largest allowed number of capacities");
    std::istringstream in("1 10 1 extra");
    std::ostringstream out;
    sweepCommand(in, w, h, out);
    check(out.str() == "Usage: SWEEP minCapacity maxCapacity step\n", "SWEEP prints its usage for extra arguments");
}

static void testSweepAndCompareKeepMain() {
    Workload w = hotWork(400);
    for (int m = 0; m < 3; m++) {
        Cache c(4, m == 1 ? Mode::LRU : Mode::FIFO);
        if (m == 2) {
            c.setAdaptive();
            replayWorkload(c, getRequests(lruSeq(130)));
        }
        std::string v;
        c.put("x", "1");
        c.put("y", "2");
        c.get("x", v);
        std::string before = mainState(c);
        auto entries = c.entries();
        int hits = c.hits(), misses = c.misses(), evictions = c.evictions();
        ExperimentHistory h;
        recordCompare(h, &c, w);
        runSweep(w, h, "1 12 3");
        recordCompare(h, &c, w);
        std::string suffix = ", case " + std::to_string(m + 1);
        check(c.entries() == entries && c.hits() == hits && c.misses() == misses &&
              c.evictions() == evictions, "history, COMPARE and SWEEP leave the main cache data alone" + suffix);
        check(mainState(c) == before && c.adaptive() == (m == 2) && c.isValid(),
              "history, COMPARE and SWEEP leave the main mode and adaptive state alone" + suffix);
        check(h.records().size() == 18, "COMPARE and SWEEP records are all kept" + suffix);
    }
}

static void testExportFile() {
    const std::string path = "tmp_test_export.csv";
    std::remove(path.c_str());
    ExperimentHistory h;
    Workload w = hotWork(200);
    Cache c(3);
    std::string text;
    check(!runExport(h, path, text) && !std::ifstream(path).good() && text.find("no experiment results") != std::string::npos,
          "EXPORT with no results is rejected and creates no file");
    recordCompare(h, &c, w);
    check(runExport(h, path, text) && text.find("Exported 3 rows (1 experiments) to " + path) != std::string::npos,
          "EXPORT writes the recorded results");
    check(readFile(path) == historyToCsv(h), "exported file contains the header and every row");
    runSweep(w, h, "2 6 2");
    check(runExport(h, path, text), "EXPORT can be repeated");
    std::vector<std::string> lines = splitLines(readFile(path));
    check(lines.size() == 1 + 3 + 9 && h.records().size() == 12 && h.experiments() == 4,
          "EXPORT keeps earlier records and adds the new ones");
    check(splitCsvLine(lines[1])[10] == "COMPARE" && splitCsvLine(lines[4])[10] == "SWEEP",
          "exported rows keep their order");
    std::remove(path.c_str());
    check(runExport(h, "TMP_TEST_EXPORT.CSV", text), "EXPORT accepts an upper case extension");
    std::remove("TMP_TEST_EXPORT.CSV");
}

static void testExportErrors() {
    ExperimentHistory h;
    Workload w = hotWork(100);
    Cache c(3);
    recordCompare(h, &c, w);
    std::string text;
    bool rejected = true;
    for (const char* bad : {"", "results", "results.txt", ".csv", "csv", "a.csv b.csv", "tmp_no_such_folder_xyz/out.csv"}) {
        rejected = rejected && !runExport(h, bad, text);
    }
    check(rejected && !std::filesystem::exists("tmp_no_such_folder_xyz"),
          "invalid file names and missing folders are rejected");
    runExport(h, "tmp_no_such_folder_xyz/out.csv", text);
    check(text.find("could not write") != std::string::npos, "write errors show a clear message");
    runExport(h, "data.txt", text);
    check(text.find(".csv") != std::string::npos, "wrong extension shows a clear message");
    std::istringstream in("a.csv b.csv");
    std::ostringstream out;
    exportCommand(in, h, out);
    check(out.str() == "Usage: EXPORT filename.csv\n", "EXPORT prints its usage for extra arguments");
    std::filesystem::create_directory("tmp_test_dir.csv");
    check(!runExport(h, "tmp_test_dir.csv", text) && text.find("could not write") != std::string::npos,
          "EXPORT to a folder path fails gracefully");
    std::filesystem::remove_all("tmp_test_dir.csv");
    check(h.records().size() == 3, "failed exports do not change the history");
    check(!validCsvName(std::string("bad\nname.csv")), "control characters are not allowed in file names");
}

// ---------- Phase 8: charts ----------

static const std::string CHART_TEST_DIR = "tmp_test_charts";

static bool fileExists(const std::string& name) {
    return std::filesystem::exists(CHART_TEST_DIR + "/" + name);
}

static std::string chartText(const std::string& name) {
    return readFile(CHART_TEST_DIR + "/" + name);
}

static void testChartsNoData() {
    std::filesystem::remove_all(CHART_TEST_DIR);
    ExperimentHistory h;
    std::ostringstream out;
    check(generateCharts(h, CHART_TEST_DIR, out) == 0 && !std::filesystem::exists(CHART_TEST_DIR) &&
          out.str().find("No experiment results yet") != std::string::npos,
          "CHARTS with no data creates nothing and explains why");
    std::istringstream in("now");
    std::ostringstream out2;
    check(!chartsCommand(in, h, out2) && out2.str() == "Usage: CHARTS\n", "CHARTS prints its usage for extra arguments");
}

static void testChartsPartialData() {
    std::filesystem::remove_all(CHART_TEST_DIR);
    ExperimentHistory h;
    Workload w = hotWork(400);
    Cache c(4);
    recordCompare(h, &c, w);
    std::ostringstream out;
    int created = generateCharts(h, CHART_TEST_DIR, out);
    std::string text = out.str();
    check(created == 2 && fileExists("chart1_policy_hit_rates.svg") && fileExists("chart3_adaptive_switches.svg") &&
          !fileExists("chart2_hit_rate_vs_capacity.svg") && !fileExists("chart4_workload_types.svg"),
          "one COMPARE gives the policy and switch charts only");
    check(text.find("Skipped Hit rate vs capacity: it needs results for at least 2 different capacities") != std::string::npos &&
          text.find("Skipped Workload type comparison: it needs at least 2") != std::string::npos,
          "missing charts are explained instead of drawn");
    CompareResult r = compareWorkload(4, w.requests);
    std::string svg = chartText("chart1_policy_hit_rates.svg");
    check(svg.find("<svg") == 0 && svg.find("</svg>") != std::string::npos &&
          svg.find("Hit rate by policy") != std::string::npos && svg.find("Hit rate (%)") != std::string::npos &&
          svg.find("FIFO") != std::string::npos && svg.find("LRU") != std::string::npos &&
          svg.find("Adaptive") != std::string::npos, "policy chart has a title, axis label and legend");
    check(svg.find(">" + num(100.0 * r.fifo.hits / 400, 1) + "<") != std::string::npos &&
          svg.find(">" + num(100.0 * r.lru.hits / 400, 1) + "<") != std::string::npos &&
          svg.find(">" + num(100.0 * r.adaptive.hits / 400, 1) + "<") != std::string::npos,
          "policy chart shows the recorded hit rates");
    std::string sw = chartText("chart3_adaptive_switches.svg");
    check(sw.find("Adaptive policy switches") != std::string::npos && sw.find("HOTSET cap 4") != std::string::npos &&
          sw.find(">" + std::to_string(r.switches) + "<") != std::string::npos,
          "switch chart shows the recorded switch count");
    std::filesystem::remove_all(CHART_TEST_DIR);
}

static void testChartsFullData() {
    std::filesystem::remove_all(CHART_TEST_DIR);
    ExperimentHistory h;
    Workload hot = hotWork(400);
    runSweep(hot, h, "2 8 2");
    Generator g;
    Workload zipf;
    runWorkload(g, zipf, "ZIPF 30 400 1.1");
    Workload scan;
    runWorkload(g, scan, "SCAN 100");
    Cache c(4);
    recordCompare(h, &c, zipf);
    recordCompare(h, &c, scan);
    std::ostringstream out;
    check(generateCharts(h, CHART_TEST_DIR, out) == 4, "all four charts are created with enough data");
    check(fileExists("chart1_policy_hit_rates.svg") && fileExists("chart2_hit_rate_vs_capacity.svg") &&
          fileExists("chart3_adaptive_switches.svg") && fileExists("chart4_workload_types.svg"),
          "chart files have the expected names");
    std::string cap = chartText("chart2_hit_rate_vs_capacity.svg");
    CompareResult r = compareWorkload(6, hot.requests);
    check(cap.find("Hit rate vs cache capacity") != std::string::npos && cap.find("<polyline") != std::string::npos &&
          cap.find("capacity 6: " + num(100.0 * r.lru.hits / 400, 1)) != std::string::npos &&
          cap.find("Cache capacity") != std::string::npos, "capacity chart uses the recorded sweep results");
    std::string types = chartText("chart4_workload_types.svg");
    CompareResult zr = compareWorkload(4, zipf.requests);
    check(types.find("HOTSET") != std::string::npos && types.find("ZIPF") != std::string::npos &&
          types.find("SCAN") != std::string::npos && types.find("capacity 4") != std::string::npos &&
          types.find(">" + num(100.0 * zr.lru.hits / 400, 1) + "<") != std::string::npos,
          "workload chart compares the types at one shared capacity");
    std::string again = chartText("chart1_policy_hit_rates.svg");
    check(again.find("SCAN") != std::string::npos, "policy chart uses the latest experiment");
    std::filesystem::remove_all(CHART_TEST_DIR);
}

static void testChartsDifferentData() {
    std::filesystem::remove_all(CHART_TEST_DIR);
    Cache c(3);
    ExperimentHistory a, b;
    recordCompare(a, &c, hotWork(300));
    Workload other = makeWork("ODD&<TYPE>", mixedRequests());
    recordCompare(b, &c, other);
    std::ostringstream out;
    generateCharts(a, CHART_TEST_DIR, out);
    std::string first = chartText("chart1_policy_hit_rates.svg");
    generateCharts(b, CHART_TEST_DIR, out);
    std::string second = chartText("chart1_policy_hit_rates.svg");
    check(first != second, "chart content depends on the recorded results");
    check(second.find("ODD&amp;&lt;TYPE&gt;") != std::string::npos && second.find("ODD&<") == std::string::npos,
          "chart text is escaped for SVG");
    ExperimentHistory sameCap;
    Workload zipf;
    Generator g;
    runWorkload(g, zipf, "ZIPF 10 200 1");
    recordCompare(sameCap, &c, zipf);
    recordCompare(sameCap, &c, zipf);
    std::ostringstream out2;
    std::filesystem::remove_all(CHART_TEST_DIR);
    check(generateCharts(sameCap, CHART_TEST_DIR, out2) == 2 && !fileExists("chart2_hit_rate_vs_capacity.svg") &&
          !fileExists("chart4_workload_types.svg"), "repeating one workload at one capacity does not fake a trend");
    ExperimentHistory noGets;
    noGets.add("COMPARE", "PUTS", "p", 1, 3, compareWorkload(3, {{Op::PUT, "a", "1"}}));
    std::ostringstream out3;
    std::filesystem::remove_all(CHART_TEST_DIR);
    check(generateCharts(noGets, CHART_TEST_DIR, out3) == 1 && !fileExists("chart1_policy_hit_rates.svg") &&
          out3.str().find("no GET requests") != std::string::npos,
          "results without GET requests are not drawn as hit rates");
    std::filesystem::remove_all(CHART_TEST_DIR);
}

static void testChartsFileErrors() {
    std::filesystem::remove_all("tmp_test_chart_file");
    { std::ofstream blocker("tmp_test_chart_file"); blocker << "x"; }
    ExperimentHistory h;
    Cache c(3);
    recordCompare(h, &c, hotWork(100));
    std::ostringstream out;
    check(generateCharts(h, "tmp_test_chart_file", out) == 0 && out.str().find("could not create the folder") != std::string::npos,
          "chart folder errors are reported");
    std::remove("tmp_test_chart_file");
    std::ostringstream out2;
    std::filesystem::remove_all(CHART_TEST_DIR);
    std::filesystem::create_directories(CHART_TEST_DIR + "/chart1_policy_hit_rates.svg");
    generateCharts(h, CHART_TEST_DIR, out2);
    check(out2.str().find("Error: could not write") != std::string::npos, "chart write errors are reported");
    std::filesystem::remove_all(CHART_TEST_DIR);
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
    testAdaptiveEnable();
    testWindowRecording();
    testNoEarlyEvaluation();
    testEvaluationSchedule();
    testWindowLatest();
    testShadowSimulation();
    testShadowsStartEmpty();
    testEqualKeepsPolicy();
    testFifoBetter();
    testLruBetter();
    testSwitchCounter();
    testMainSurvivesSwitch();
    testShadowStatsSeparate();
    testAdaptiveToManual();
    testReenterAdaptive();
    testClearAdaptive();
    testCreateResetsAdaptive();
    testAdaptiveStress();
    testSeed();
    testHotSet();
    testScan();
    testChanging();
    testReplayOrder();
    testReplayRejected();
    testReplayReset();
    testReplayFifoLru();
    testReplayAdaptive();
    testReplayRepeat();
    testInteractiveGet();
    testCompareRejected();
    testCompareSameInput();
    testCompareFreshState();
    testCompareFifo();
    testCompareLru();
    testCompareAdaptive();
    testCompareCalculations();
    testCompareRepeat();
    testCompareKeepsMainCache();
    testZipfProbabilities();
    testZipfReproducible();
    testZipfUniform();
    testZipfConcentration();
    testZipfCommand();
    testZipfWithPolicies();
    testZipfReplay();
    testCsvHeaderAndValues();
    testHistoryKeepsCompares();
    testHistoryLimit();
    testSweepRecords();
    testSweepRejected();
    testSweepAndCompareKeepMain();
    testExportFile();
    testExportErrors();
    testChartsNoData();
    testChartsPartialData();
    testChartsFullData();
    testChartsDifferentData();
    testChartsFileErrors();
    std::cout << "\nPassed: " << passed << ", Failed: " << failed << "\n";
    return failed == 0 ? 0 : 1;
}
