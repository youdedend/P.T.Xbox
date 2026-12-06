#include "engine/core/log.h"
#include "engine/platform/os.h"
#ifdef PT_XBOX_UWP
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "uwp_platform.h"
#endif

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>

namespace pt {
namespace {

std::mutex g_log_mutex;
FILE* g_log_file = nullptr;
#ifdef PT_XBOX_UWP
std::atomic<bool> g_boot_log_mirror{false};
#endif
uint64_t g_tick = 0;
const bool g_log_ticks = [] {
    const char* value = std::getenv("PT_LOG_TICKS");
    return value && *value == '1';
}();

const char* LevelTag(LogLevel level) {
    switch (level) {
    case LogLevel::Debug: return "debug";
    case LogLevel::Info: return "info";
    case LogLevel::Warn: return "warn";
    case LogLevel::Error: return "error";
    }
    return "?";
}

}

#ifdef PT_XBOX_UWP
void SetBootLogMirror(bool enabled) {
    g_boot_log_mirror.store(enabled, std::memory_order_relaxed);
}
#endif

void LogSetFile(const std::filesystem::path& path) {
    std::lock_guard lock(g_log_mutex);
    if (g_log_file) {
        std::fclose(g_log_file);
    }
    g_log_file = os::OpenFile(path, "w");
}

double LogClock() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return duration<double>(steady_clock::now() - start).count();
}

void LogWrite(LogLevel level, std::string_view text) {
    const double seconds = LogClock();
    std::lock_guard lock(g_log_mutex);
    char tick[32] = "";
    if (g_log_ticks) {
        std::snprintf(tick, sizeof(tick), "#%llu ", static_cast<unsigned long long>(g_tick));
    }
    std::fprintf(stderr, "[%9.3f] %-5s %s%.*s\n", seconds, LevelTag(level), tick, static_cast<int>(text.size()), text.data());
    if (g_log_file) {
        std::fprintf(g_log_file, "[%9.3f] %-5s %s%.*s\n", seconds, LevelTag(level), tick, static_cast<int>(text.size()), text.data());
        std::fflush(g_log_file);
    }
#ifdef PT_XBOX_UWP
    char prefix[64];
    const int n = std::snprintf(prefix, sizeof(prefix), "[%9.3f] %-5s %s", seconds, LevelTag(level), tick);
    std::string line;
    line.reserve(static_cast<size_t>(std::max(n, 0)) + text.size() + 1);
    if (n > 0) {
        line.append(prefix, static_cast<size_t>(n));
    }
    line.append(text);
    line.push_back('\n');
    if (g_boot_log_mirror.load(std::memory_order_relaxed) && (level == LogLevel::Warn || level == LogLevel::Error)) {
        uwp::BootLog(line.c_str());
    }
#ifdef _DEBUG
    OutputDebugStringA(line.c_str());
#endif
    uwp::BroadcastNetLog(line);
#endif
}

bool LogTryWrite(LogLevel level, std::string_view text) {
    const double seconds = LogClock();
    std::unique_lock lock(g_log_mutex, std::try_to_lock);
    if (!lock.owns_lock()) return false;
    if (g_log_file) {
        std::fprintf(g_log_file, "[%9.3f] %-5s %.*s\n", seconds, LevelTag(level), static_cast<int>(text.size()), text.data());
        std::fflush(g_log_file);
    }
    return true;
}

void LogSetTick(uint64_t tick) {
    std::lock_guard lock(g_log_mutex);
    g_tick = tick;
}

}
