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
#include <io.h>
#include "uwp_platform.h"
#endif

#include <algorithm>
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
std::filesystem::path g_log_path;
#ifdef PT_XBOX_UWP
FILE* g_log_mirror_file = nullptr;
std::filesystem::path g_log_mirror_path;
std::atomic<bool> g_boot_log_mirror{false};
#endif
std::chrono::steady_clock::time_point g_last_durable_flush{};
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

void FlushFile(FILE* file, bool durable) {
    if (!file) return;
    std::fflush(file);
#ifdef PT_XBOX_UWP
    if (durable) {
        const intptr_t value = _get_osfhandle(_fileno(file));
        if (value != -1) ::FlushFileBuffers(reinterpret_cast<HANDLE>(value));
    }
#else
    (void)durable;
#endif
}

#ifdef PT_XBOX_UWP
void WriteSessionBanner(FILE* file, std::string_view session_id) {
    if (!file || session_id.empty()) return;
    SYSTEMTIME now{};
    GetSystemTime(&now);
    std::fprintf(file, "=== NEW SESSION %04u-%02u-%02uT%02u:%02u:%02u.%03uZ (%.*s) ===\r\n",
                 static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth), static_cast<unsigned>(now.wDay),
                 static_cast<unsigned>(now.wHour), static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond),
                 static_cast<unsigned>(now.wMilliseconds), static_cast<int>(session_id.size()), session_id.data());
    FlushFile(file, true);
}
#endif

void FlushForMessage(LogLevel level) {
    const auto now = std::chrono::steady_clock::now();
#ifdef PT_XBOX_UWP
    const bool durable = level == LogLevel::Warn || level == LogLevel::Error ||
                         g_last_durable_flush.time_since_epoch().count() == 0 ||
                         now - g_last_durable_flush >= std::chrono::seconds(2);
    FlushFile(g_log_file, durable);
    FlushFile(g_log_mirror_file, durable);
    if (durable) g_last_durable_flush = now;
#else
    (void)now;
    FlushFile(g_log_file, false);
#endif
}

}

#ifdef PT_XBOX_UWP
void SetBootLogMirror(bool enabled) {
    g_boot_log_mirror.store(enabled, std::memory_order_relaxed);
}
#endif

void LogSetFile(const std::filesystem::path& path, std::string_view session_id) {
    std::lock_guard lock(g_log_mutex);
    if (g_log_file) {
        FlushFile(g_log_file, true);
        std::fclose(g_log_file);
    }
    g_log_path = path;
    g_log_file = path.empty() ? nullptr : os::OpenFile(path, "w");
#ifdef PT_XBOX_UWP
    if (g_log_file) {
        WriteSessionBanner(g_log_file, session_id);
        g_last_durable_flush = std::chrono::steady_clock::now();
    }
#else
    (void)session_id;
#endif
}

#ifdef PT_XBOX_UWP
bool LogSetMirrorFile(const std::filesystem::path& path, std::string_view session_id) {
    std::lock_guard lock(g_log_mutex);
    if (path == g_log_path && !path.empty()) return false;
    if (!path.empty() && path == g_log_mirror_path && g_log_mirror_file) return true;
    if (g_log_mirror_file) {
        FlushFile(g_log_mirror_file, true);
        std::fclose(g_log_mirror_file);
        g_log_mirror_file = nullptr;
    }
    g_log_mirror_path.clear();
    if (path.empty()) return true;
    g_log_mirror_file = os::OpenFile(path, "w");
    if (!g_log_mirror_file) return false;
    g_log_mirror_path = path;
    WriteSessionBanner(g_log_mirror_file, session_id);
    g_last_durable_flush = std::chrono::steady_clock::now();
    return true;
}
#endif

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
    }
#ifdef PT_XBOX_UWP
    if (g_log_mirror_file) {
        std::fprintf(g_log_mirror_file, "[%9.3f] %-5s %s%.*s\r\n", seconds, LevelTag(level), tick,
                     static_cast<int>(text.size()), text.data());
    }
#endif
    FlushForMessage(level);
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
    }
#ifdef PT_XBOX_UWP
    if (g_log_mirror_file) {
        std::fprintf(g_log_mirror_file, "[%9.3f] %-5s %.*s\r\n", seconds, LevelTag(level), static_cast<int>(text.size()), text.data());
    }
#endif
    FlushForMessage(level);
    return true;
}

void LogFlush() {
    std::lock_guard lock(g_log_mutex);
    FlushFile(g_log_file, true);
#ifdef PT_XBOX_UWP
    FlushFile(g_log_mirror_file, true);
#endif
    g_last_durable_flush = std::chrono::steady_clock::now();
}

void LogSetTick(uint64_t tick) {
    std::lock_guard lock(g_log_mutex);
    g_tick = tick;
}

}
