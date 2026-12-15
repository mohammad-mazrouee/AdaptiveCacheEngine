#ifndef CACHE_H
#define CACHE_H

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

enum class Mode { FIFO, LRU };

const int WINDOW_SIZE = 100;
const int EVAL_INTERVAL = 25;

struct Node {
    std::string key;
    std::string value;
    Node* prev;
    Node* next;
};

class Cache {
public:
    explicit Cache(int capacity, Mode mode = Mode::FIFO);
    ~Cache();
    Cache(const Cache&) = delete;
    Cache& operator=(const Cache&) = delete;

    void put(const std::string& key, const std::string& value);
    bool get(const std::string& key, std::string& value);
    bool remove(const std::string& key);
    bool contains(const std::string& key) const;
    bool setMode(Mode mode);
    bool setAdaptive();
    void restartPolicy();
    void clear();

    std::vector<std::pair<std::string, std::string>> entries() const;
    std::string hitRateText() const;
    bool isValid() const;

    int capacity() const;
    int size() const;
    int hits() const;
    int misses() const;
    int evictions() const;
    Mode mode() const;
    bool adaptive() const;
    int switches() const;
    int evaluations() const;
    int windowSize() const;
    int untilEval() const;
    std::vector<std::string> windowKeys() const;
    const Cache* shadow(Mode mode) const;
    std::string modeName() const;

private:
    int capacity_;
    Mode mode_;
    int hits_;
    int misses_;
    int evictions_;
    Node* head_;
    Node* tail_;
    std::unordered_map<std::string, Node*> table_;
    bool adaptive_;
    int switches_;
    int evaluations_;
    int untilEval_;
    int windowStart_;
    int windowCount_;
    std::vector<std::string> window_;
    Cache* fifoShadow_;
    Cache* lruShadow_;
    Mode startPolicy_;

    void unlink(Node* node);
    void addFront(Node* node);
    void evictOne();
    void trackGet(const std::string& key);
    void evaluate();
    void resetTracking();
};

#endif
