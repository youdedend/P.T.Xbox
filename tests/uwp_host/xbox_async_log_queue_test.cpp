#include "engine/core/xbox_async_log_queue.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>

int main() {
    using namespace std::chrono_literals;
    pt::xbox::AsyncLogQueue queue;
    std::mutex mutex;
    std::condition_variable cv;
    bool entered = false, release = false;
    std::string output;
    std::atomic<int> flushes{0};
    queue.Start([&](std::string_view line) {
        std::unique_lock lock(mutex);
        if (!entered) { entered = true; cv.notify_one(); cv.wait(lock, [&] { return release; }); }
        output.append(line);
    }, [&] { ++flushes; });
    bool ok = queue.Enqueue("first\n");
    {
        std::unique_lock lock(mutex);
        ok = cv.wait_for(lock, 2s, [&] { return entered; }) && ok;
    }
    const auto before = std::chrono::steady_clock::now();
    ok = queue.Enqueue("second\n") && ok;
    queue.RequestFlush();
    ok = std::chrono::steady_clock::now() - before < 200ms && ok;
    // A stalled drive cannot grow the queued data without bound.
    ok = !queue.Enqueue(std::string(2u * 1024u * 1024u + 1u, 'x')) && queue.Dropped() == 1 && ok;
    {
        std::lock_guard lock(mutex); release = true;
    }
    cv.notify_one();
    queue.Stop();
    ok = output == "first\nsecond\n" && flushes > 0 && ok;
    queue.Start([&](std::string_view line) { output.append(line); }, [&] { ++flushes; });
    ok = queue.Enqueue("third\n") && ok;
    queue.Stop();
    ok = output == "first\nsecond\nthird\n" && queue.Dropped() == 0 && ok;
    std::puts(ok ? "Xbox async mirror queue: PASS" : "Xbox async mirror queue: FAIL");
    return ok ? 0 : 1;
}
