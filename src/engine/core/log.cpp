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
#include <fileapifromapp.h>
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
std::filesystem::path g_log_path;
#ifdef PT_XBOX_UWP
struct XboxLogFile {
    HANDLE handle = INVALID_HANDLE_VALUE;
    std::filesystem::path path;
    DWORD error = 0;
    uint64_t bytes = 0;
};
XboxLogFile g_primary;
XboxLogFile g_mirror;
#else
FILE* g_log_file = nullptr;
#endif
#ifdef PT_XBOX_UWP
std::atomic<bool> g_boot_log_mirror{false};
std::atomic<bool> g_boot_phase{true};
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

#ifdef PT_XBOX_UWP
void CloseXboxLog(XboxLogFile& file) {
    if (file.handle != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(file.handle);
        CloseHandle(file.handle);
        file.handle = INVALID_HANDLE_VALUE;
    }
}

void WriteXboxLog(XboxLogFile& file, std::string_view text) {
    if (file.handle == INVALID_HANDLE_VALUE) return;
    while (!text.empty()) {
        const DWORD count = static_cast<DWORD>(std::min<size_t>(text.size(), 0x7fffffffu));
        DWORD written = 0;
        if (!WriteFile(file.handle, text.data(), count, &written, nullptr)) {
            file.error = GetLastError();
            return;
        }
        if (!written) { file.error = ERROR_WRITE_FAULT; return; }
        file.bytes += written;
        text.remove_prefix(written);
    }
}

void FlushXboxLog(XboxLogFile& file) {
    if (file.handle != INVALID_HANDLE_VALUE && !FlushFileBuffers(file.handle)) file.error = GetLastError();
}

void OpenXboxLog(XboxLogFile& file, const std::filesystem::path& path, std::string_view session_id) {
    CloseXboxLog(file);
    file.path = path;
    file.error = 0;
    file.bytes = 0;
    if (path.empty()) return;
    if (path.has_parent_path()) uwp::CreateDirectoriesFromApp(path.parent_path());
    // Copy, rather than rename, so the current log remains intact if rotation fails.
    if (uwp::FileExistsFromApp(path)) {
        auto previous = path.parent_path() / (path.stem().wstring() + L".prev" + path.extension().wstring());
        if (!uwp::CopyFileFromApp(path, previous)) {
            file.error = GetLastError();
            if (!file.error) file.error = ERROR_WRITE_FAULT;
            return;
        }
    }
    CREATEFILE2_EXTENDED_PARAMETERS ext{};
    ext.dwSize = sizeof(ext);
    ext.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
    ext.dwFileFlags = FILE_FLAG_WRITE_THROUGH;
    file.handle = CreateFile2FromAppW(path.c_str(), GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, CREATE_ALWAYS, &ext);
    if (file.handle == INVALID_HANDLE_VALUE) { file.error = GetLastError(); return; }
    SYSTEMTIME now{};
    GetSystemTime(&now);
    char banner[256];
    const int n = std::snprintf(banner, sizeof(banner),
        "=== NEW SESSION %04u-%02u-%02uT%02u:%02u:%02u.%03uZ (%.*s) ===\r\n",
        static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth), static_cast<unsigned>(now.wDay),
        static_cast<unsigned>(now.wHour), static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond),
        static_cast<unsigned>(now.wMilliseconds), static_cast<int>(std::min<size_t>(session_id.size(), 100)), session_id.data());
    if (n > 0) WriteXboxLog(file, std::string_view(banner, static_cast<size_t>(n)));
    FlushXboxLog(file);
}

void FlushForMessage(LogLevel level) {
    const auto now = std::chrono::steady_clock::now();
    if (g_boot_phase.load(std::memory_order_relaxed) || level == LogLevel::Warn || level == LogLevel::Error ||
        g_last_durable_flush.time_since_epoch().count() == 0 ||
        now - g_last_durable_flush >= std::chrono::seconds(2)) {
        FlushXboxLog(g_primary);
        FlushXboxLog(g_mirror);
        g_last_durable_flush = now;
    }
}
#else
void FlushFile(FILE* file, bool) { if (file) std::fflush(file); }
void FlushForMessage(LogLevel) { FlushFile(g_log_file, false); }
#endif

}

#ifdef PT_XBOX_UWP
void LogSetBootPhase(bool boot) { g_boot_phase.store(boot, std::memory_order_relaxed); }

void SetBootLogMirror(bool enabled) {
    g_boot_log_mirror.store(enabled, std::memory_order_relaxed);
}
#endif

void LogSetFile(const std::filesystem::path& path, std::string_view session_id) {
    std::lock_guard lock(g_log_mutex);
    g_log_path = path;
#ifdef PT_XBOX_UWP
    OpenXboxLog(g_primary, path, session_id);
#else
    if (g_log_file) { FlushFile(g_log_file, true); std::fclose(g_log_file); }
    g_log_file = path.empty() ? nullptr : os::OpenFile(path, "w");
    (void)session_id;
#endif
}

#ifdef PT_XBOX_UWP
bool LogSetMirrorFile(const std::filesystem::path& path, std::string_view session_id) {
    std::lock_guard lock(g_log_mutex);
    if (path == g_log_path && !path.empty()) return false;
    if (!path.empty() && path == g_mirror.path && g_mirror.handle != INVALID_HANDLE_VALUE) return true;
    OpenXboxLog(g_mirror, path, session_id);
    return path.empty() || g_mirror.handle != INVALID_HANDLE_VALUE;
}

XboxLogStatus LogGetXboxStatus() {
    std::lock_guard lock(g_log_mutex);
    const auto snapshot = [](const XboxLogFile& f) {
        return XboxLogSinkStatus{f.path, f.handle != INVALID_HANDLE_VALUE, f.error, f.bytes};
    };
    return {snapshot(g_primary), snapshot(g_mirror)};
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
#ifdef PT_XBOX_UWP
    char xbox_prefix[64];
    const int prefix_size = std::snprintf(xbox_prefix, sizeof(xbox_prefix), "[%9.3f] %-5s %s", seconds, LevelTag(level), tick);
    std::string xbox_line(xbox_prefix, static_cast<size_t>(std::max(prefix_size, 0)));
    xbox_line.append(text);
    xbox_line.append("\r\n");
    WriteXboxLog(g_primary, xbox_line);
    WriteXboxLog(g_mirror, xbox_line);
#else
    if (g_log_file) {
        std::fprintf(g_log_file, "[%9.3f] %-5s %s%.*s\n", seconds, LevelTag(level), tick, static_cast<int>(text.size()), text.data());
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
#ifdef PT_XBOX_UWP
    char prefix[64];
    const int n = std::snprintf(prefix, sizeof(prefix), "[%9.3f] %-5s ", seconds, LevelTag(level));
    std::string line(prefix, static_cast<size_t>(std::max(n, 0)));
    line.append(text);
    line.append("\r\n");
    WriteXboxLog(g_primary, line);
    WriteXboxLog(g_mirror, line);
#else
    if (g_log_file) {
        std::fprintf(g_log_file, "[%9.3f] %-5s %.*s\n", seconds, LevelTag(level), static_cast<int>(text.size()), text.data());
    }
#endif
    FlushForMessage(level);
    return true;
}

void LogFlush() {
    std::lock_guard lock(g_log_mutex);
#ifdef PT_XBOX_UWP
    FlushXboxLog(g_primary);
    FlushXboxLog(g_mirror);
#else
    FlushFile(g_log_file, true);
#endif
    g_last_durable_flush = std::chrono::steady_clock::now();
}

void LogSetTick(uint64_t tick) {
    std::lock_guard lock(g_log_mutex);
    g_tick = tick;
}

}
