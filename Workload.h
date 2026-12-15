#ifndef WORKLOAD_H
#define WORKLOAD_H

#include "Cache.h"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

const int DEFAULT_SEED = 42;
const int MAX_COUNT = 1000000;
const int PREVIEW_SIZE = 10;

enum class Op { GET, PUT, REMOVE };

struct Request {
    Op op;
    std::string key;
    std::string value;
};

struct Workload {
    std::string type;
    std::string params;
    int seed;
    std::vector<Request> requests;
};

struct ReplayResult {
    int executed;
    int switches;
};

struct PolicyResult {
    int hits;
    int misses;
    int evictions;
    int executed;
};

struct CompareResult {
    PolicyResult fifo;
    PolicyResult lru;
    PolicyResult adaptive;
    int evaluations;
    int switches;
    Mode finalMode;
};

class Generator {
public:
    Generator() : seed_(DEFAULT_SEED) {}

    void setSeed(int seed) { seed_ = seed; }
    int seed() const { return seed_; }

    std::vector<Request> hotSet(int count, int hotSize) {
        restart();
        std::vector<Request> out;
        for (int i = 0; i < count; i++) {
            out.push_back({Op::GET, pick("HOT_", hotSize), ""});
        }
        return out;
    }

    std::vector<Request> scan(int count) {
        std::vector<Request> out;
        for (int i = 1; i <= count; i++) {
            out.push_back({Op::GET, "SCAN_" + std::to_string(i), ""});
        }
        return out;
    }

    std::vector<Request> changing(int count, int phaseLength, int hotSize) {
        restart();
        std::vector<Request> out;
        for (int i = 0; i < count; i++) {
            bool first = (i / phaseLength) % 2 == 0;
            out.push_back({Op::GET, pick(first ? "GROUP_A_" : "GROUP_B_", hotSize), ""});
        }
        return out;
    }

private:
    int seed_;
    std::mt19937 engine_;

    void restart() {
        engine_.seed(static_cast<std::mt19937::result_type>(seed_));
    }

    std::string pick(const std::string& prefix, int size) {
        unsigned long number = engine_() % static_cast<unsigned long>(size);
        return prefix + std::to_string(number + 1);
    }
};

inline std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return std::toupper(c); });
    return s;
}

inline bool parseInt(const std::string& s, int& out) {
    try {
        size_t pos = 0;
        long long v = std::stoll(s, &pos);
        if (pos != s.size() || v > 2147483647LL || v < -2147483648LL) {
            return false;
        }
        out = static_cast<int>(v);
        return true;
    } catch (...) {
        return false;
    }
}

inline bool hasExtra(std::istringstream& in) {
    std::string t;
    return static_cast<bool>(in >> t);
}

inline std::string opName(Op op) {
    if (op == Op::GET) {
        return "GET";
    }
    if (op == Op::PUT) {
        return "PUT";
    }
    return "REMOVE";
}

inline ReplayResult replayWorkload(Cache& cache, const std::vector<Request>& requests) {
    cache.clear();
    cache.restartPolicy();
    int switchesBefore = cache.switches();
    int executed = 0;
    for (const Request& r : requests) {
        if (r.op == Op::GET) {
            std::string value;
            if (!cache.get(r.key, value)) {
                cache.put(r.key, "data_" + r.key);
            }
        } else if (r.op == Op::PUT) {
            cache.put(r.key, r.value);
        } else {
            cache.remove(r.key);
        }
        executed++;
    }
    return {executed, cache.switches() - switchesBefore};
}

inline bool seedCommand(std::istringstream& in, Generator& gen, std::ostream& out) {
    std::string text;
    in >> text;
    if (text.empty() || hasExtra(in)) {
        out << "Usage: SEED value\n";
        return false;
    }
    int seed = 0;
    if (!parseInt(text, seed)) {
        out << "Error: seed must be an integer between -2147483648 and 2147483647.\n";
        return false;
    }
    gen.setSeed(seed);
    out << "Active seed: " << seed << "\n";
    return true;
}

inline void showWorkload(const Workload& work, std::ostream& out) {
    out << "Workload generated: " << work.type << "\n";
    out << "Requests:   " << work.requests.size() << "\n";
    out << "Parameters: " << work.params << "\n";
    out << "Seed:       " << work.seed;
    if (work.type == "SCAN") {
        out << " (not used by SCAN)";
    }
    out << "\n";
    int shown = std::min(PREVIEW_SIZE, static_cast<int>(work.requests.size()));
    out << "First " << shown << ":\n";
    for (int i = 0; i < shown; i++) {
        const Request& r = work.requests[i];
        out << "  " << (i + 1) << ". " << opName(r.op) << " " << r.key << "\n";
    }
}

inline bool workloadCommand(std::istringstream& in, Generator& gen,
                            Workload& work, std::ostream& out) {
    std::string type;
    in >> type;
    type = upper(type);
    std::vector<std::string> names;
    std::string usage;
    if (type == "HOTSET") {
        names = {"count", "hotSize"};
        usage = "WORKLOAD HOTSET count hotSize";
    } else if (type == "SCAN") {
        names = {"count"};
        usage = "WORKLOAD SCAN count";
    } else if (type == "CHANGING") {
        names = {"count", "phaseLength", "hotSize"};
        usage = "WORKLOAD CHANGING count phaseLength hotSize";
    } else {
        if (!type.empty()) {
            out << "Error: unsupported workload type '" << type << "'.\n";
        }
        out << "Usage: WORKLOAD HOTSET|SCAN|CHANGING ...\n";
        return false;
    }

    std::vector<int> nums;
    for (const std::string& name : names) {
        std::string text;
        if (!(in >> text)) {
            out << "Usage: " << usage << "\n";
            return false;
        }
        int number = 0;
        if (!parseInt(text, number) || number <= 0) {
            out << "Error: " << name << " must be a positive integer up to 2147483647.\n";
            return false;
        }
        nums.push_back(number);
    }
    if (hasExtra(in)) {
        out << "Usage: " << usage << "\n";
        return false;
    }
    if (nums[0] > MAX_COUNT) {
        out << "Error: count cannot be larger than " << MAX_COUNT << ".\n";
        return false;
    }

    std::string params = names[0] + "=" + std::to_string(nums[0]);
    for (size_t i = 1; i < names.size(); i++) {
        params += ", " + names[i] + "=" + std::to_string(nums[i]);
    }
    work.type = type;
    work.params = params;
    work.seed = gen.seed();
    if (type == "HOTSET") {
        work.requests = gen.hotSet(nums[0], nums[1]);
    } else if (type == "SCAN") {
        work.requests = gen.scan(nums[0]);
    } else {
        work.requests = gen.changing(nums[0], nums[1], nums[2]);
    }
    showWorkload(work, out);
    return true;
}

inline bool replayCommand(std::istringstream& in, Cache* cache,
                          const Workload& work, std::ostream& out) {
    if (hasExtra(in)) {
        out << "Usage: REPLAY\n";
        return false;
    }
    if (cache == nullptr) {
        out << "No cache yet. Use CREATE capacity first.\n";
        return false;
    }
    if (work.requests.empty()) {
        out << "Error: no workload generated yet. Use WORKLOAD first.\n";
        return false;
    }
    out << "Replaying " << work.type << " (" << work.params << ", seed="
        << work.seed << ")...\n";
    ReplayResult result = replayWorkload(*cache, work.requests);
    out << "Replay complete.\n";
    out << "Requests executed: " << result.executed << "\n";
    out << "Hits:        " << cache->hits() << "\n";
    out << "Misses:      " << cache->misses() << "\n";
    out << "Hit rate:    " << cache->hitRateText() << "\n";
    out << "Evictions:   " << cache->evictions() << "\n";
    out << "Entries:     " << cache->size() << " / " << cache->capacity() << "\n";
    if (cache->adaptive()) {
        out << "Mode:        ADAPTIVE (final policy " << cache->modeName() << ")\n";
        out << "Evaluations: " << cache->evaluations() << "\n";
        out << "Switches:    " << result.switches << " (this replay)\n";
    } else {
        out << "Mode:        " << cache->modeName() << "\n";
    }
    return true;
}

inline std::string rateText(int hits, int misses) {
    int total = hits + misses;
    if (total == 0) {
        return "N/A";
    }
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << (100.0 * hits / total) << "%";
    return out.str();
}

inline PolicyResult runOne(Cache& cache, const std::vector<Request>& requests) {
    ReplayResult run = replayWorkload(cache, requests);
    return {cache.hits(), cache.misses(), cache.evictions(), run.executed};
}

inline CompareResult compareWorkload(int capacity, const std::vector<Request>& requests) {
    Cache fifo(capacity, Mode::FIFO);
    Cache lru(capacity, Mode::LRU);
    Cache adaptive(capacity, Mode::FIFO);
    adaptive.setAdaptive();
    CompareResult result;
    result.fifo = runOne(fifo, requests);
    result.lru = runOne(lru, requests);
    result.adaptive = runOne(adaptive, requests);
    result.evaluations = adaptive.evaluations();
    result.switches = adaptive.switches();
    result.finalMode = adaptive.mode();
    return result;
}

inline void compareRow(const std::string& name, const PolicyResult& r, std::ostream& out) {
    out << std::left << std::setw(12) << name << std::setw(8) << r.hits
        << std::setw(10) << r.misses << std::setw(12) << rateText(r.hits, r.misses)
        << r.evictions << "\n";
}

inline bool compareCommand(std::istringstream& in, const Cache* cache,
                           const Workload& work, std::ostream& out) {
    if (hasExtra(in)) {
        out << "Usage: COMPARE\n";
        return false;
    }
    if (cache == nullptr) {
        out << "No cache yet. Use CREATE capacity first.\n";
        return false;
    }
    if (work.requests.empty()) {
        out << "Error: no workload generated yet. Use WORKLOAD first.\n";
        return false;
    }
    CompareResult result = compareWorkload(cache->capacity(), work.requests);
    out << "COMPARISON REPORT\n";
    out << "Workload: " << work.type << " (" << work.params << ", seed=" << work.seed << ")\n";
    out << "Requests: " << work.requests.size() << "\n";
    out << "Capacity: " << cache->capacity() << "\n\n";
    out << std::left << std::setw(12) << "Policy" << std::setw(8) << "Hits"
        << std::setw(10) << "Misses" << std::setw(12) << "Hit Rate" << "Evictions\n";
    compareRow("FIFO", result.fifo, out);
    compareRow("LRU", result.lru, out);
    compareRow("ADAPTIVE", result.adaptive, out);
    out << "\nAdaptive details:\n";
    out << "Evaluations: " << result.evaluations << "\n";
    out << "Policy switches: " << result.switches << "\n";
    out << "Final policy: " << (result.finalMode == Mode::FIFO ? "FIFO" : "LRU") << "\n";
    out << "Your main cache was not changed.\n";
    return true;
}

#endif
