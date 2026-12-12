#pragma once

#include <cstdint>
#include <filesystem>
#include <format>
#include <string_view>
#include <utility>

namespace pt {

enum class LogLevel { Debug, Info, Warn, Error };

void LogWrite(LogLevel level, std::string_view text);
void LogSetFile(const std::filesystem::path& path, std::string_view session_id = {});
void LogFlush();
#ifdef PT_XBOX_UWP
struct XboxLogSinkStatus {
    std::filesystem::path path;
    bool open;
    uint32_t error;
    uint64_t bytes;
    uint32_t rotation_error;
    uint64_t dropped_lines;
};
struct XboxLogStatus { XboxLogSinkStatus primary; XboxLogSinkStatus mirror; };
XboxLogStatus LogGetXboxStatus();
void LogSetBootPhase(bool boot);
bool LogSetMirrorFile(const std::filesystem::path& path, std::string_view session_id = {});
void SetBootLogMirror(bool enabled);
#endif
bool LogTryWrite(LogLevel level, std::string_view text);
void LogSetTick(uint64_t tick);
double LogClock();

template <typename... Args>
void LogDebug(std::format_string<Args...> fmt, Args&&... args) {
    LogWrite(LogLevel::Debug, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void LogInfo(std::format_string<Args...> fmt, Args&&... args) {
    LogWrite(LogLevel::Info, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void LogWarn(std::format_string<Args...> fmt, Args&&... args) {
    LogWrite(LogLevel::Warn, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void LogError(std::format_string<Args...> fmt, Args&&... args) {
    LogWrite(LogLevel::Error, std::format(fmt, std::forward<Args>(args)...));
}

}
