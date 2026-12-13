#include "Cache.h"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

static std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return std::toupper(c); });
    return s;
}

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

static bool parseInt(const std::string& s, int& out) {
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

static bool hasExtra(std::istringstream& in) {
    std::string t;
    return static_cast<bool>(in >> t);
}

static bool notReady(const std::string& cmd) {
    return cmd == "WORKLOAD" || cmd == "GENERATE" ||
           cmd == "SEED" || cmd == "REPLAY" || cmd == "COMPARE" ||
           cmd == "EXPORT";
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
        std::cout << "Usage: CREATE capacity [FIFO|LRU]\n";
        return;
    }
    int cap = 0;
    if (!parseInt(capText, cap) || cap <= 0) {
        std::cout << "Error: capacity must be a positive integer.\n";
        return;
    }
    Mode mode = Mode::FIFO;
    if (!modeText.empty()) {
        int r = readMode(modeText, mode);
        if (r == 1) {
            std::cout << "Adaptive mode is not available in the current version.\n";
            return;
        }
        if (r == 2) {
            std::cout << "Error: mode must be FIFO or LRU.\n";
            return;
        }
    }
    cache.reset(new Cache(cap, mode));
    std::cout << "Cache created. Capacity: " << cap << ", mode: "
              << cache->modeName() << "\n";
}

static void doMode(std::istringstream& in, Cache& cache) {
    std::string text;
    in >> text;
    if (text.empty() || hasExtra(in)) {
        std::cout << "Usage: MODE FIFO|LRU\n";
        return;
    }
    Mode mode = Mode::FIFO;
    int r = readMode(text, mode);
    if (r == 1) {
        std::cout << "Adaptive mode is not available in the current version.\n";
        return;
    }
    if (r == 2) {
        std::cout << "Error: unsupported mode '" << text << "'. Use FIFO or LRU.\n";
        return;
    }
    if (cache.setMode(mode)) {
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
    std::cout << "Cache cleared. Capacity: " << cache.capacity() << ", mode: "
              << cache.modeName() << ". Statistics reset.\n";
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
    if (cache.get(key, value)) {
        std::cout << "HIT: " << value << "\n";
    } else {
        std::cout << "MISS: key not found\n";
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
    std::cout << "Mode:      " << cache.modeName() << "\n";
}

int main() {
    std::unique_ptr<Cache> cache;
    std::string line;
    std::cout << "Adaptive Cache Engine - Phase 2\n";
    std::cout << "Commands: CREATE, PUT, GET, REMOVE, MODE, CLEAR, DISPLAY, STATS, EXIT\n";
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
