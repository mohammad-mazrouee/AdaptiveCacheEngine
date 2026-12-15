#include "Cache.h"

#include <iomanip>
#include <sstream>
#include <stdexcept>

Cache::Cache(int capacity, Mode mode)
    : capacity_(capacity), mode_(mode), hits_(0), misses_(0), evictions_(0),
      head_(nullptr), tail_(nullptr), adaptive_(false), switches_(0),
      evaluations_(0), untilEval_(WINDOW_SIZE), windowStart_(0), windowCount_(0),
      fifoShadow_(nullptr), lruShadow_(nullptr), startPolicy_(mode) {
    if (capacity <= 0) {
        throw std::invalid_argument("capacity must be positive");
    }
    head_ = new Node{"", "", nullptr, nullptr};
    tail_ = new Node{"", "", nullptr, nullptr};
    head_->next = tail_;
    tail_->prev = head_;
}

Cache::~Cache() {
    delete fifoShadow_;
    delete lruShadow_;
    Node* cur = head_;
    while (cur != nullptr) {
        Node* nxt = cur->next;
        delete cur;
        cur = nxt;
    }
}

void Cache::unlink(Node* node) {
    node->prev->next = node->next;
    node->next->prev = node->prev;
}

void Cache::addFront(Node* node) {
    node->prev = head_;
    node->next = head_->next;
    head_->next->prev = node;
    head_->next = node;
}

void Cache::evictOne() {
    Node* last = tail_->prev;
    if (last == head_) {
        return;
    }
    unlink(last);
    table_.erase(last->key);
    delete last;
    evictions_++;
}

void Cache::put(const std::string& key, const std::string& value) {
    auto it = table_.find(key);
    if (it != table_.end()) {
        it->second->value = value;
        if (mode_ == Mode::LRU) {
            unlink(it->second);
            addFront(it->second);
        }
        return;
    }
    if (static_cast<int>(table_.size()) >= capacity_) {
        evictOne();
    }
    Node* node = new Node{key, value, nullptr, nullptr};
    addFront(node);
    table_[key] = node;
}

bool Cache::get(const std::string& key, std::string& value) {
    auto it = table_.find(key);
    bool found = it != table_.end();
    if (found) {
        hits_++;
        if (mode_ == Mode::LRU) {
            unlink(it->second);
            addFront(it->second);
        }
        value = it->second->value;
    } else {
        misses_++;
    }
    if (adaptive_) {
        trackGet(key);
    }
    return found;
}

bool Cache::remove(const std::string& key) {
    auto it = table_.find(key);
    if (it == table_.end()) {
        return false;
    }
    Node* node = it->second;
    unlink(node);
    table_.erase(it);
    delete node;
    return true;
}

bool Cache::contains(const std::string& key) const {
    return table_.find(key) != table_.end();
}

bool Cache::setMode(Mode mode) {
    if (adaptive_) {
        adaptive_ = false;
        resetTracking();
    }
    if (mode == mode_) {
        return false;
    }
    mode_ = mode;
    return true;
}

bool Cache::setAdaptive() {
    if (adaptive_) {
        return false;
    }
    adaptive_ = true;
    startPolicy_ = mode_;
    window_.assign(WINDOW_SIZE, std::string());
    if (fifoShadow_ == nullptr) {
        fifoShadow_ = new Cache(capacity_, Mode::FIFO);
        lruShadow_ = new Cache(capacity_, Mode::LRU);
    }
    resetTracking();
    return true;
}

void Cache::restartPolicy() {
    if (adaptive_) {
        mode_ = startPolicy_;
    }
}

void Cache::resetTracking() {
    windowStart_ = 0;
    windowCount_ = 0;
    untilEval_ = WINDOW_SIZE;
    evaluations_ = 0;
    if (fifoShadow_ != nullptr) {
        fifoShadow_->clear();
    }
    if (lruShadow_ != nullptr) {
        lruShadow_->clear();
    }
}

void Cache::trackGet(const std::string& key) {
    if (windowCount_ < WINDOW_SIZE) {
        window_[(windowStart_ + windowCount_) % WINDOW_SIZE] = key;
        windowCount_++;
    } else {
        window_[windowStart_] = key;
        windowStart_ = (windowStart_ + 1) % WINDOW_SIZE;
    }
    untilEval_--;
    if (untilEval_ == 0) {
        evaluate();
        untilEval_ = EVAL_INTERVAL;
    }
}

static void replay(Cache& shadow, const std::string& key) {
    std::string value;
    if (!shadow.get(key, value)) {
        shadow.put(key, "");
    }
}

void Cache::evaluate() {
    fifoShadow_->clear();
    lruShadow_->clear();
    for (int i = 0; i < windowCount_; i++) {
        const std::string& key = window_[(windowStart_ + i) % WINDOW_SIZE];
        replay(*fifoShadow_, key);
        replay(*lruShadow_, key);
    }
    evaluations_++;
    int fifoHits = fifoShadow_->hits();
    int lruHits = lruShadow_->hits();
    Mode best = mode_;
    if (fifoHits > lruHits) {
        best = Mode::FIFO;
    } else if (lruHits > fifoHits) {
        best = Mode::LRU;
    }
    if (best != mode_) {
        mode_ = best;
        switches_++;
    }
}

void Cache::clear() {
    Node* cur = head_->next;
    while (cur != tail_) {
        Node* nxt = cur->next;
        delete cur;
        cur = nxt;
    }
    head_->next = tail_;
    tail_->prev = head_;
    table_.clear();
    hits_ = 0;
    misses_ = 0;
    evictions_ = 0;
    resetTracking();
}

std::vector<std::pair<std::string, std::string>> Cache::entries() const {
    std::vector<std::pair<std::string, std::string>> out;
    if (mode_ == Mode::FIFO) {
        for (Node* cur = tail_->prev; cur != head_; cur = cur->prev) {
            out.push_back({cur->key, cur->value});
        }
    } else {
        for (Node* cur = head_->next; cur != tail_; cur = cur->next) {
            out.push_back({cur->key, cur->value});
        }
    }
    return out;
}

std::string Cache::hitRateText() const {
    int total = hits_ + misses_;
    if (total == 0) {
        return "N/A";
    }
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << (100.0 * hits_ / total) << "%";
    return out.str();
}

bool Cache::isValid() const {
    if (head_->prev != nullptr || tail_->next != nullptr) {
        return false;
    }
    int count = 0;
    Node* cur = head_->next;
    Node* before = head_;
    while (cur != tail_) {
        if (cur == nullptr || cur->prev != before) {
            return false;
        }
        auto it = table_.find(cur->key);
        if (it == table_.end() || it->second != cur) {
            return false;
        }
        count++;
        if (count > capacity_) {
            return false;
        }
        before = cur;
        cur = cur->next;
    }
    if (tail_->prev != before) {
        return false;
    }
    if (count != static_cast<int>(table_.size())) {
        return false;
    }
    if (windowCount_ < 0 || windowCount_ > WINDOW_SIZE) {
        return false;
    }
    if (!adaptive_ && windowCount_ != 0) {
        return false;
    }
    if (untilEval_ < 1 || untilEval_ > WINDOW_SIZE) {
        return false;
    }
    if (fifoShadow_ != nullptr &&
        (!fifoShadow_->isValid() || fifoShadow_->capacity() != capacity_)) {
        return false;
    }
    if (lruShadow_ != nullptr &&
        (!lruShadow_->isValid() || lruShadow_->capacity() != capacity_)) {
        return false;
    }
    return true;
}

int Cache::capacity() const { return capacity_; }
int Cache::size() const { return static_cast<int>(table_.size()); }
int Cache::hits() const { return hits_; }
int Cache::misses() const { return misses_; }
int Cache::evictions() const { return evictions_; }
Mode Cache::mode() const { return mode_; }
bool Cache::adaptive() const { return adaptive_; }
int Cache::switches() const { return switches_; }
int Cache::evaluations() const { return evaluations_; }
int Cache::windowSize() const { return windowCount_; }
int Cache::untilEval() const { return untilEval_; }

std::vector<std::string> Cache::windowKeys() const {
    std::vector<std::string> out;
    for (int i = 0; i < windowCount_; i++) {
        out.push_back(window_[(windowStart_ + i) % WINDOW_SIZE]);
    }
    return out;
}

const Cache* Cache::shadow(Mode mode) const {
    return mode == Mode::FIFO ? fifoShadow_ : lruShadow_;
}

std::string Cache::modeName() const {
    return mode_ == Mode::FIFO ? "FIFO" : "LRU";
}
