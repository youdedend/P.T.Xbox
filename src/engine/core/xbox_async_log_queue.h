#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace pt::xbox {
// The worker never holds the queue mutex while doing disk I/O. In particular a
// stalled USB stick cannot block a game-frame log write or a suspend flush.
class AsyncLogQueue {
public:
    ~AsyncLogQueue() { Stop(); }
    AsyncLogQueue(const AsyncLogQueue&) = delete;
    AsyncLogQueue& operator=(const AsyncLogQueue&) = delete;
    AsyncLogQueue() = default;

    void Start(std::function<void(std::string_view)> write, std::function<void()> flush) {
        Stop();
        std::lock_guard lock(mutex_);
        write_ = std::move(write); flush_ = std::move(flush);
        stopping_ = false; flush_pending_ = false; dropped_ = 0;
        worker_ = std::thread([this] { Run(); });
    }
    bool Enqueue(std::string_view line) {
        std::lock_guard lock(mutex_);
        if (!worker_.joinable() || stopping_) return false;
        if (line.size() > kMaxBytes || bytes_ > kMaxBytes - line.size()) { ++dropped_; return false; }
        pending_.emplace_back(line);
        bytes_ += line.size();
        changed_.notify_one();
        return true;
    }
    void RequestFlush() {
        std::lock_guard lock(mutex_);
        if (worker_.joinable() && !stopping_) { flush_pending_ = true; changed_.notify_one(); }
    }
    void Stop() {
        {
            std::lock_guard lock(mutex_);
            if (!worker_.joinable()) return;
            stopping_ = true;
            changed_.notify_one();
        }
        worker_.join();
        std::lock_guard lock(mutex_);
        pending_.clear(); bytes_ = 0; write_ = {}; flush_ = {};
    }
    size_t Dropped() const { return dropped_.load(); }

private:
    void Run() {
        for (;;) {
            std::deque<std::string> batch;
            bool flush = false;
            bool stop = false;
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [this] { return stopping_ || flush_pending_ || !pending_.empty(); });
                batch.swap(pending_); bytes_ = 0;
                flush = std::exchange(flush_pending_, false);
                stop = stopping_;
            }
            for (const auto& line : batch) write_(line);
            if (flush || stop) flush_();
            if (stop) return;
        }
    }
    static constexpr size_t kMaxBytes = 2u * 1024u * 1024u;
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::string> pending_;
    size_t bytes_ = 0;
    bool stopping_ = false;
    bool flush_pending_ = false;
    std::atomic<size_t> dropped_{0};
    std::function<void(std::string_view)> write_;
    std::function<void()> flush_;
    std::thread worker_;
};
}
