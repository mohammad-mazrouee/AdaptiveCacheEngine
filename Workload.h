#ifndef WORKLOAD_H
#define WORKLOAD_H

#include "Cache.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

const int DEFAULT_SEED = 42;
const int MAX_COUNT = 1000000;
const int PREVIEW_SIZE = 10;
const double MAX_ZIPF_S = 10.0;
const size_t MAX_HISTORY = 5000;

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

struct ExperimentRecord {
    int id;
    std::string source;
    std::string workload;
    std::string params;
    int seed;
    std::string algorithm;
    int capacity;
    int requests;
    int hits;
    int misses;
    int evictions;
    int switches;
};

class ExperimentHistory {
public:
    ExperimentHistory() : nextId_(1) {}

    bool hasRoom(size_t rows) const { return records_.size() + rows <= MAX_HISTORY; }

    int add(const std::string& source, const std::string& type, const std::string& params,
            int seed, int capacity, const CompareResult& r) {
        if (!hasRoom(3)) {
            return 0;
        }
        int id = nextId_++;
        addRow(id, source, type, params, seed, "FIFO", capacity, r.fifo, 0);
        addRow(id, source, type, params, seed, "LRU", capacity, r.lru, 0);
        addRow(id, source, type, params, seed, "ADAPTIVE", capacity, r.adaptive, r.switches);
        return id;
    }

    const std::vector<ExperimentRecord>& records() const { return records_; }
    int experiments() const { return nextId_ - 1; }

private:
    int nextId_;
    std::vector<ExperimentRecord> records_;

    void addRow(int id, const std::string& source, const std::string& type,
                const std::string& params, int seed, const std::string& algorithm,
                int capacity, const PolicyResult& p, int switches) {
        records_.push_back({id, source, type, params, seed, algorithm, capacity,
                            p.executed, p.hits, p.misses, p.evictions, switches});
    }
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

    static std::vector<double> zipfProbabilities(int n, double s) {
        std::vector<double> weights;
        double total = 0.0;
        for (int rank = 1; rank <= n; rank++) {
            double weight = std::pow(static_cast<double>(rank), -s);
            weights.push_back(weight);
            total += weight;
        }
        for (double& w : weights) {
            w /= total;
        }
        return weights;
    }

    std::vector<Request> zipf(int count, int n, double s) {
        restart();
        std::vector<double> probs = zipfProbabilities(n, s);
        std::vector<double> cumulative;
        double running = 0.0;
        for (double p : probs) {
            running += p;
            cumulative.push_back(running);
        }
        cumulative.back() = 1.0;
        std::vector<Request> out;
        for (int i = 0; i < count; i++) {
            double u = static_cast<double>(engine_()) / 4294967296.0;
            size_t index = std::upper_bound(cumulative.begin(), cumulative.end(), u) -
                           cumulative.begin();
            out.push_back({Op::GET, "ZIPF_" + std::to_string(index + 1), ""});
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

inline bool parseDouble(const std::string& s, double& out) {
    size_t start = (!s.empty() && (s[0] == '-' || s[0] == '+')) ? 1 : 0;
    bool digit = false;
    bool dot = false;
    for (size_t i = start; i < s.size(); i++) {
        if (std::isdigit(static_cast<unsigned char>(s[i]))) {
            digit = true;
        } else if (s[i] == '.' && !dot) {
            dot = true;
        } else {
            return false;
        }
    }
    if (!digit) {
        return false;
    }
    try {
        out = std::stod(s);
        return std::isfinite(out);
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

inline std::string rateText(int hits, int misses) {
    int total = hits + misses;
    if (total == 0) {
        return "N/A";
    }
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << (100.0 * hits / total) << "%";
    return out.str();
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
    if (work.type == "ZIPF" && !work.requests.empty()) {
        int top = 0;
        for (const Request& r : work.requests) {
            if (r.key == "ZIPF_1") {
                top++;
            }
        }
        out << "Rank 1 key: ZIPF_1 is " << rateText(top, static_cast<int>(work.requests.size()) - top)
            << " of the requests\n";
    }
    int shown = std::min(PREVIEW_SIZE, static_cast<int>(work.requests.size()));
    out << "First " << shown << ":\n";
    for (int i = 0; i < shown; i++) {
        const Request& r = work.requests[i];
        out << "  " << (i + 1) << ". " << opName(r.op) << " " << r.key << "\n";
    }
}

inline bool zipfCommand(std::istringstream& in, Generator& gen, Workload& work,
                        std::ostream& out) {
    const std::string usage = "Usage: WORKLOAD ZIPF N count s\n";
    std::string nText, countText, sText;
    if (!(in >> nText >> countText >> sText) || hasExtra(in)) {
        out << usage;
        return false;
    }
    int n = 0;
    int count = 0;
    if (!parseInt(nText, n) || n <= 0) {
        out << "Error: N must be a positive integer up to 2147483647.\n";
        return false;
    }
    if (!parseInt(countText, count) || count <= 0) {
        out << "Error: count must be a positive integer up to 2147483647.\n";
        return false;
    }
    double s = 0.0;
    if (!parseDouble(sText, s)) {
        out << "Error: s must be a number such as 0, 0.5 or 1.2.\n";
        return false;
    }
    if (s < 0.0) {
        out << "Error: s cannot be negative.\n";
        return false;
    }
    if (n > MAX_COUNT) {
        out << "Error: N cannot be larger than " << MAX_COUNT << ".\n";
        return false;
    }
    if (count > MAX_COUNT) {
        out << "Error: count cannot be larger than " << MAX_COUNT << ".\n";
        return false;
    }
    if (s > MAX_ZIPF_S) {
        out << "Error: s cannot be larger than " << MAX_ZIPF_S << ".\n";
        return false;
    }
    std::ostringstream params;
    params << "N=" << n << ", count=" << count << ", s=" << s;
    work.type = "ZIPF";
    work.params = params.str();
    work.seed = gen.seed();
    work.requests = gen.zipf(count, n, s);
    showWorkload(work, out);
    return true;
}

inline bool workloadCommand(std::istringstream& in, Generator& gen,
                            Workload& work, std::ostream& out) {
    std::string type;
    in >> type;
    type = upper(type);
    if (type == "ZIPF") {
        return zipfCommand(in, gen, work, out);
    }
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
        out << "Usage: WORKLOAD HOTSET|SCAN|CHANGING|ZIPF ...\n";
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
                           const Workload& work, std::ostream& out,
                           ExperimentHistory* history = nullptr) {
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
    if (history != nullptr) {
        int id = history->add("COMPARE", work.type, work.params, work.seed,
                              cache->capacity(), result);
        if (id > 0) {
            out << "Saved as experiment #" << id << " (" << history->experiments()
                << " recorded).\n";
        } else {
            out << "Warning: experiment history is full. This result was not saved.\n";
        }
    }
    return true;
}

#endif
