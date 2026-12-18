#include "Cache.h"
#include "Report.h"
#include "Workload.h"

#include <cctype>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

static std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) {
        a++;
    }
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) {
        b--;
    }
    return s.substr(a, b - a);
}

static bool notReady(const std::string& cmd) {
    return cmd == "GENERATE";
}

static int readMode(const std::string& text, Mode& mode) {
    std::string m = upper(text);
    if (m == "FIFO") {
        mode = Mode::FIFO;
        return 0;
    }
    if (m == "LRU") {
        mode = Mode::LRU;
        return 0;
    }
    if (m == "ADAPTIVE") {
        return 1;
    }
    return 2;
}

static void doCreate(std::istringstream& in, std::unique_ptr<Cache>& cache) {
    std::string capText, modeText;
    in >> capText >> modeText;
    if (capText.empty() || hasExtra(in)) {
        std::cout << "Usage: CREATE capacity [FIFO|LRU|ADAPTIVE]\n";
        return;
    }
    int cap = 0;
    if (!parseInt(capText, cap) || cap <= 0) {
        std::cout << "Error: capacity must be a positive integer up to 2147483647.\n";
        return;
    }
    Mode mode = Mode::FIFO;
    bool adaptive = false;
    if (!modeText.empty()) {
        int r = readMode(modeText, mode);
        if (r == 1) {
            adaptive = true;
        }
        if (r == 2) {
            std::cout << "Error: mode must be FIFO, LRU or ADAPTIVE.\n";
            return;
        }
    }
    cache.reset(new Cache(cap, mode));
    if (adaptive) {
        cache->setAdaptive();
    }
    std::cout << "Cache created. Capacity: " << cap << ", mode: ";
    if (adaptive) {
        std::cout << "ADAPTIVE (active policy " << cache->modeName() << ")\n";
    } else {
        std::cout << cache->modeName() << "\n";
    }
}

static void doMode(std::istringstream& in, Cache& cache) {
    std::string text;
    in >> text;
    if (text.empty() || hasExtra(in)) {
        std::cout << "Usage: MODE FIFO|LRU|ADAPTIVE\n";
        return;
    }
    Mode mode = Mode::FIFO;
    int r = readMode(text, mode);
    if (r == 2) {
        std::cout << "Error: unsupported mode '" << text
                  << "'. Use FIFO, LRU or ADAPTIVE.\n";
        return;
    }
    if (r == 1) {
        if (cache.setAdaptive()) {
            std::cout << "Mode changed to ADAPTIVE. Active policy: "
                      << cache.modeName() << ". Entries kept.\n";
            std::cout << "Rolling window cleared. First evaluation after "
                      << WINDOW_SIZE << " GET requests, then every "
                      << EVAL_INTERVAL << ".\n";
        } else {
            std::cout << "Mode is already ADAPTIVE. No change.\n";
        }
        return;
    }
    bool wasAdaptive = cache.adaptive();
    bool changed = cache.setMode(mode);
    if (wasAdaptive) {
        std::cout << "Adaptive mode stopped. Mode is now " << cache.modeName()
                  << ". Entries kept.\n";
    } else if (changed) {
        std::cout << "Mode changed to " << cache.modeName() << ". Entries kept.\n";
    } else {
        std::cout << "Mode is already " << cache.modeName() << ". No change.\n";
    }
}

static void doClear(std::istringstream& in, Cache& cache) {
    if (hasExtra(in)) {
        std::cout << "Usage: CLEAR\n";
        return;
    }
    cache.clear();
    std::cout << "Cache cleared. Capacity: " << cache.capacity() << ", mode: ";
    if (cache.adaptive()) {
        std::cout << "ADAPTIVE (active policy " << cache.modeName() << ")";
    } else {
        std::cout << cache.modeName();
    }
    std::cout << ". Statistics reset.";
    if (cache.adaptive()) {
        std::cout << " Rolling window and shadow caches cleared.";
    }
    std::cout << "\n";
}

static void doPut(std::istringstream& in, Cache& cache) {
    std::string key, value;
    in >> key;
    std::getline(in, value);
    value = trim(value);
    if (key.empty() || value.empty()) {
        std::cout << "Usage: PUT key value\n";
        return;
    }
    int before = cache.evictions();
    cache.put(key, value);
    std::cout << "OK";
    if (cache.evictions() > before) {
        std::cout << " (one entry evicted)";
    }
    std::cout << "\n";
}

static void doGet(std::istringstream& in, Cache& cache) {
    std::string key;
    in >> key;
    if (key.empty() || hasExtra(in)) {
        std::cout << "Usage: GET key\n";
        return;
    }
    std::string value;
    int switchesBefore = cache.switches();
    if (cache.get(key, value)) {
        std::cout << "HIT: " << value << "\n";
    } else {
        std::cout << "MISS: key not found\n";
    }
    if (cache.switches() > switchesBefore) {
        std::cout << "Adaptive: policy switched to " << cache.modeName() << "\n";
    }
}

static void doRemove(std::istringstream& in, Cache& cache) {
    std::string key;
    in >> key;
    if (key.empty() || hasExtra(in)) {
        std::cout << "Usage: REMOVE key\n";
        return;
    }
    if (cache.remove(key)) {
        std::cout << "Removed: " << key << "\n";
    } else {
        std::cout << "Key not found: " << key << "\n";
    }
}

static void doDisplay(const Cache& cache) {
    auto items = cache.entries();
    if (items.empty()) {
        std::cout << "Cache is empty.\n";
        return;
    }
    if (cache.mode() == Mode::FIFO) {
        std::cout << "FIFO order (oldest -> newest):\n";
    } else {
        std::cout << "LRU order (most recently used -> least recently used):\n";
    }
    for (size_t i = 0; i < items.size(); i++) {
        std::cout << (i + 1) << ". " << items[i].first << " = "
                  << items[i].second << "\n";
    }
}

static void doStats(const Cache& cache) {
    std::cout << "Capacity:  " << cache.capacity() << "\n";
    std::cout << "Entries:   " << cache.size() << "\n";
    std::cout << "Hits:      " << cache.hits() << "\n";
    std::cout << "Misses:    " << cache.misses() << "\n";
    std::cout << "Hit rate:  " << cache.hitRateText() << "\n";
    std::cout << "Evictions: " << cache.evictions() << "\n";
    if (!cache.adaptive()) {
        std::cout << "Mode:      " << cache.modeName() << "\n";
        return;
    }
    std::cout << "Mode:      ADAPTIVE\n";
    std::cout << "Policy:    " << cache.modeName() << " (active)\n";
    std::cout << "Adaptive tracking:\n";
    std::cout << "  Window filled:          " << cache.windowSize() << " / "
              << WINDOW_SIZE << "\n";
    std::cout << "  GETs until evaluation:  " << cache.untilEval() << "\n";
    std::cout << "  Policy switches:        " << cache.switches() << "\n";
    std::cout << "  Evaluations done:       " << cache.evaluations() << "\n";
    if (cache.evaluations() == 0) {
        std::cout << "  Last evaluation:        none yet (first one after "
                  << WINDOW_SIZE << " GET requests)\n";
        return;
    }
    const Cache* fifo = cache.shadow(Mode::FIFO);
    const Cache* lru = cache.shadow(Mode::LRU);
    std::cout << "  Last evaluation (shadow caches, last " << WINDOW_SIZE
              << " GETs):\n";
    std::cout << "    FIFO shadow hits:     " << fifo->hits() << " ("
              << fifo->hitRateText() << ")\n";
    std::cout << "    LRU shadow hits:      " << lru->hits() << " ("
              << lru->hitRateText() << ")\n";
}

int main() {
    std::unique_ptr<Cache> cache;
    Generator gen;
    Workload work;
    ExperimentHistory history;
    std::string line;
    std::cout << "Adaptive Cache Engine\n";
    std::cout << "Commands: CREATE, PUT, GET, REMOVE, MODE, CLEAR, DISPLAY, STATS, EXIT\n";
    std::cout << "          SEED, WORKLOAD, REPLAY, COMPARE\n";
    std::cout << "          SWEEP, EXPORT, CHARTS\n";
    std::cout << "Default seed: " << DEFAULT_SEED << "\n";
    while (true) {
        std::cout << "cache> " << std::flush;
        if (!std::getline(std::cin, line)) {
            break;
        }
        std::istringstream in(line);
        std::string cmd;
        if (!(in >> cmd)) {
            continue;
        }
        cmd = upper(cmd);
        if (cmd == "EXIT") {
            if (hasExtra(in)) {
                std::cout << "Usage: EXIT\n";
                continue;
            }
            break;
        }
        if (cmd == "CREATE") {
            doCreate(in, cache);
            continue;
        }
        if (cmd == "SEED") {
            seedCommand(in, gen, std::cout);
            continue;
        }
        if (cmd == "WORKLOAD") {
            workloadCommand(in, gen, work, std::cout);
            continue;
        }
        if (cmd == "REPLAY") {
            replayCommand(in, cache.get(), work, std::cout);
            continue;
        }
        if (cmd == "COMPARE") {
            compareCommand(in, cache.get(), work, std::cout, &history);
            continue;
        }
        if (cmd == "SWEEP") {
            sweepCommand(in, work, history, std::cout);
            continue;
        }
        if (cmd == "EXPORT") {
            exportCommand(in, history, std::cout);
            continue;
        }
        if (cmd == "CHARTS") {
            chartsCommand(in, history, std::cout);
            continue;
        }
        if (notReady(cmd)) {
            std::cout << cmd << " is not available in the current version.\n";
            continue;
        }
        bool known = cmd == "PUT" || cmd == "GET" || cmd == "REMOVE" ||
                     cmd == "DISPLAY" || cmd == "STATS" ||
                     cmd == "MODE" || cmd == "CLEAR";
        if (!known) {
            std::cout << "Unknown command: " << cmd << "\n";
            continue;
        }
        if (!cache) {
            std::cout << "No cache yet. Use CREATE capacity first.\n";
            continue;
        }
        if (cmd == "PUT") {
            doPut(in, *cache);
        } else if (cmd == "GET") {
            doGet(in, *cache);
        } else if (cmd == "REMOVE") {
            doRemove(in, *cache);
        } else if (cmd == "MODE") {
            doMode(in, *cache);
        } else if (cmd == "CLEAR") {
            doClear(in, *cache);
        } else if (cmd == "DISPLAY") {
            if (hasExtra(in)) {
                std::cout << "Usage: DISPLAY\n";
            } else {
                doDisplay(*cache);
            }
        } else if (cmd == "STATS") {
            if (hasExtra(in)) {
                std::cout << "Usage: STATS\n";
            } else {
                doStats(*cache);
            }
        }
    }
    std::cout << "Goodbye.\n";
    return 0;
}
