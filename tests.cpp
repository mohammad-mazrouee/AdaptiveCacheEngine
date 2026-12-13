#include "Cache.h"

#include <iostream>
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
    std::cout << "\nPassed: " << passed << ", Failed: " << failed << "\n";
    return failed == 0 ? 0 : 1;
}
