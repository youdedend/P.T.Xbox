// Sole C++/CX (/ZW) translation unit in P.T. Xbox UWP.
// Bridges WinRT CoreWindow / ApplicationData / Package / HdmiDisplayInformation to pure ISO C++20.

#define SDL_MAIN_HANDLED
#define SDL_WINRT_METADATA_FILE_AVAILABLE 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <fileapifromapp.h>
#include <gamingdeviceinformation.h>
#include <windows.applicationmodel.core.h>
#include <windows.ui.core.h>
#include <windows.ui.viewmanagement.h>
#include <windows.system.h>
#include <winternl.h>
#include <unknwn.h>
#include <atomic>
#include <cstdio>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <io.h>
#include <string>
#include <system_error>

#include "uwp_platform.h"
#include "build_id.h"

namespace pt {
void LogFlush();
}

#pragma comment(lib, "runtimeobject.lib")

extern "C" int pt_xbox_main(int argc, char** argv);
extern "C" void pt_xbox_on_suspending() noexcept;
extern "C" void pt_xbox_on_resuming() noexcept;
extern "C" void pt_xbox_register_back_requested() noexcept;

namespace pt::uwp {

namespace {

Windows::Foundation::EventRegistrationToken g_suspending_token{};
Windows::Foundation::EventRegistrationToken g_resuming_token{};
Windows::Foundation::EventRegistrationToken g_back_requested_token{};
std::atomic_flag g_seh_crash_log_active = ATOMIC_FLAG_INIT;
std::atomic<bool> g_boot_log_started{false};
std::atomic_flag g_boot_log_busy = ATOMIC_FLAG_INIT;
std::atomic<unsigned long> g_boot_log_error{0};
std::atomic<unsigned long> g_boot_rotation_error{0};

void RegisterSuspendingHandler() {
    try {
        g_suspending_token = Windows::ApplicationModel::Core::CoreApplication::Suspending +=
            ref new Windows::Foundation::EventHandler<Windows::ApplicationModel::SuspendingEventArgs^>(
                [](Platform::Object^, Windows::ApplicationModel::SuspendingEventArgs^ args) {
                    // UWP's lifecycle window is five seconds. Stop XAudio2 and trim the
                    // graphics device before completing the deferral; no USB or other slow I/O.
                    if (args == nullptr || args->SuspendingOperation == nullptr) return;
                    auto deferral = args->SuspendingOperation->GetDeferral();
                    BootLog("PLM Suspending: acquired deferral; stopping XAudio2 and trimming DXGI");
                    pt_xbox_on_suspending();
                    deferral->Complete();
                });
        BootLog("PLM Suspending handler registered");
    } catch (Platform::Exception^) {
        BootLog("PLM Suspending handler registration failed");
    }
}

void RegisterResumingHandler() {
    try {
        g_resuming_token = Windows::ApplicationModel::Core::CoreApplication::Resuming +=
            ref new Windows::Foundation::EventHandler<Platform::Object^>(
                [](Platform::Object^, Platform::Object^) {
                    BootLog("PLM Resuming: restarting XAudio2 engine");
                    pt_xbox_on_resuming();
                });
        BootLog("PLM Resuming handler registered");
    } catch (Platform::Exception^) {
        BootLog("PLM Resuming handler registration failed");
    }
}

void RegisterBackRequestedHandler() {
    try {
        auto navigation = Windows::UI::Core::SystemNavigationManager::GetForCurrentView();
        if (navigation == nullptr) {
            BootLog("SystemNavigationManager unavailable; B cannot be mapped to app exit");
            return;
        }
        g_back_requested_token = navigation->BackRequested +=
            ref new Windows::Foundation::EventHandler<Windows::UI::Core::BackRequestedEventArgs^>(
                [](Platform::Object^, Windows::UI::Core::BackRequestedEventArgs^ args) {
                    if (args != nullptr) args->Handled = true;
                });
        BootLog("SystemNavigationManager BackRequested registered; system B is handled by the app");
    } catch (Platform::Exception^) {
        BootLog("SystemNavigationManager BackRequested registration failed");
    }
}

std::string PathToUtf8(const std::filesystem::path& path) {
    const auto value = path.u8string();
    return std::string(reinterpret_cast<const char*>(value.data()), value.size());
}

} // namespace

void BootLogImpl(const char* message) {
    // Keep this path independent of SDL, stdio, and the normal logger: this function is
    // called from WinMain before CoreApplication::Run and from early crash handlers.
    // Never wait on the logger from an exception handler or another boot thread.
    if (g_boot_log_busy.test_and_set(std::memory_order_acquire)) return;
    struct ReleaseBootLog { ~ReleaseBootLog() { g_boot_log_busy.clear(std::memory_order_release); } } release;
    try {
        auto folder = Windows::Storage::ApplicationData::Current->LocalFolder;
        if (folder == nullptr || folder->Path == nullptr) {
            g_boot_log_error.store(ERROR_PATH_NOT_FOUND);
            OutputDebugStringA("pt boot log: LocalState unavailable\n");
            return;
        }
        wchar_t path[MAX_PATH] = {};
        if (wcslen(folder->Path->Data()) + 20 >= _countof(path)) {
            g_boot_log_error.store(ERROR_BUFFER_OVERFLOW);
            OutputDebugStringA("pt boot log: LocalState path too long\n");
            return;
        }
        wcscpy_s(path, folder->Path->Data());
        wcscat_s(path, L"\\pt_boot.log");

        const bool first = !g_boot_log_started.load(std::memory_order_acquire);
        DWORD rotation_error = 0;
        if (first) {
            wchar_t previous[MAX_PATH] = {};
            wcscpy_s(previous, folder->Path->Data());
            wcscat_s(previous, L"\\pt_boot.prev.log");
            WIN32_FILE_ATTRIBUTE_DATA data{};
            if (GetFileAttributesExFromAppW(path, GetFileExInfoStandard, &data)) {
                wchar_t temporary[MAX_PATH] = {};
                wcscpy_s(temporary, folder->Path->Data());
                wcscat_s(temporary, L"\\pt_boot.prev.tmp");
                bool rotated = CopyFileFromAppW(path, temporary, FALSE) != FALSE;
                if (rotated) {
                    WIN32_FILE_ATTRIBUTE_DATA previous_data{};
                    if (GetFileAttributesExFromAppW(previous, GetFileExInfoStandard, &previous_data))
                        rotated = ReplaceFileFromAppW(previous, temporary, nullptr, 0, nullptr, nullptr) != FALSE;
                    else
                        rotated = MoveFileFromAppW(temporary, previous) != FALSE;
                }
                if (!rotated) {
                    rotation_error = GetLastError();
                    if (!rotation_error) rotation_error = ERROR_WRITE_FAULT;
                    g_boot_rotation_error.store(rotation_error);
                    DeleteFileFromAppW(temporary);
                }
            }
        }
        CREATEFILE2_EXTENDED_PARAMETERS ext{};
        ext.dwSize = sizeof(ext);
        ext.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
        ext.dwFileFlags = FILE_FLAG_WRITE_THROUGH;
        HANDLE file = CreateFile2FromAppW(path, FILE_APPEND_DATA | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, first ? CREATE_ALWAYS : OPEN_EXISTING, &ext);
        if (file == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            g_boot_log_error.store(error);
            if (!first && (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND))
                g_boot_log_started.store(false, std::memory_order_release);
            OutputDebugStringA("pt boot log: open failed; retrying on next message\n");
            return;
        }
        g_boot_log_error.store(0);
        if (first) g_boot_log_started.store(true, std::memory_order_release);

        SYSTEMTIME now{};
        GetSystemTime(&now);
        if (first) {
            char banner[256];
            const int banner_len = _snprintf_s(banner, sizeof(banner), _TRUNCATE,
                "=== NEW SESSION %04u-%02u-%02uT%02u:%02u:%02u.%03uZ (%s) ===\r\n",
                static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth), static_cast<unsigned>(now.wDay),
                static_cast<unsigned>(now.wHour), static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond),
                static_cast<unsigned>(now.wMilliseconds), PT_BUILD_ID);
            DWORD written = 0;
            if (banner_len > 0 && (!WriteFile(file, banner, static_cast<DWORD>(banner_len), &written, nullptr) || written != static_cast<DWORD>(banner_len)))
                g_boot_log_error.store(GetLastError() ? GetLastError() : ERROR_WRITE_FAULT);
            if (rotation_error) {
                char warning[128];
                const int len = _snprintf_s(warning, sizeof(warning), _TRUNCATE, "WARNING: previous boot log rotation failed (error %lu)\r\n", rotation_error);
                if (len > 0 && !WriteFile(file, warning, static_cast<DWORD>(len), &written, nullptr)) g_boot_log_error.store(GetLastError());
            }
            if (!FlushFileBuffers(file)) g_boot_log_error.store(GetLastError());
        }
        char line[2048];
        const int n = _snprintf_s(line, sizeof(line), _TRUNCATE,
            "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ %s\r\n",
            static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth), static_cast<unsigned>(now.wDay),
            static_cast<unsigned>(now.wHour), static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond),
            static_cast<unsigned>(now.wMilliseconds), message ? message : "(null)");
        if (n > 0) {
            LARGE_INTEGER end{};
            if (SetFilePointerEx(file, end, nullptr, FILE_END)) {
                DWORD written = 0;
                if (!WriteFile(file, line, static_cast<DWORD>(n), &written, nullptr) || written != static_cast<DWORD>(n))
                    g_boot_log_error.store(GetLastError() ? GetLastError() : ERROR_WRITE_FAULT);
                else if (!FlushFileBuffers(file)) g_boot_log_error.store(GetLastError());
            } else {
                g_boot_log_error.store(GetLastError());
            }
        }
        CloseHandle(file);
    } catch (Platform::Exception^) {
        g_boot_log_error.store(ERROR_GEN_FAILURE);
        OutputDebugStringA("pt boot log: WinRT exception\n");
    } catch (...) {
        g_boot_log_error.store(ERROR_GEN_FAILURE);
        OutputDebugStringA("pt boot log: unexpected exception\n");
    }
}

BootLogStatus GetBootLogStatus() noexcept {
    return {g_boot_log_started.load(), static_cast<uint32_t>(g_boot_log_error.load()),
            static_cast<uint32_t>(g_boot_rotation_error.load())};
}

int64_t NowUtcMillis() {
    FILETIME now{};
    GetSystemTimePreciseAsFileTime(&now);
    // FILETIME counts 100 ns intervals since 1601-01-01; the epoch gap is 11644473600 seconds.
    const uint64_t ticks = (static_cast<uint64_t>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
    return static_cast<int64_t>(ticks / 10000ull) - 11644473600000ll;
}

void BootLog(const char* message) {
    // This small native-only frame has no objects requiring C++ unwinding, so it can
    // safely contain SEH even though BootLogImpl uses C++/CX WinRT objects.
    __try {
        BootLogImpl(message);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

namespace {

// The last startup step, as a string literal the caller owns (never freed): reading it from
// the SEH filter must not allocate, lock, or touch anything that may already be corrupted.
std::atomic<const char*> g_last_step{"(none)"};

} // namespace

void Step(const char* label) noexcept {
    g_last_step.store(label ? label : "(null)", std::memory_order_relaxed);
}

const char* LastStep() noexcept {
    const char* label = g_last_step.load(std::memory_order_relaxed);
    return label ? label : "(none)";
}

bool BeginSehCrashLog(uintptr_t rsp) noexcept {
    // One fault logger per process: if writing its breadcrumb faults, the outer SEH
    // boundary must not recurse and overwrite the original crash context.
    if (g_seh_crash_log_active.test_and_set(std::memory_order_acq_rel)) return false;
    if (rsp == 0) return false;
    const auto* tib = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
    const uintptr_t stack_limit = reinterpret_cast<uintptr_t>(tib->StackLimit);
    const uintptr_t stack_base = reinterpret_cast<uintptr_t>(tib->StackBase);
    return stack_limit != 0 && stack_base > stack_limit && rsp >= stack_limit && rsp < stack_base;
}

void BootLogStep(const char* label) {
    Step(label);
    if (!label) return;
    char line[256];
    _snprintf_s(line, sizeof(line), _TRUNCATE, "%s enter", label);
    BootLog(line);
    pt::LogFlush();
}

HdmiDisplayModeInfo GetHdmiDisplayMode() {
    HdmiDisplayModeInfo info{};

    GAMING_DEVICE_MODEL_INFORMATION model{};
    if (SUCCEEDED(GetGamingDeviceModelInformation(&model)) &&
        model.vendorId == GAMING_DEVICE_VENDOR_ID_MICROSOFT) {
        switch (model.deviceId) {
        case GAMING_DEVICE_DEVICE_ID_XBOX_SERIES_X:
        case GAMING_DEVICE_DEVICE_ID_XBOX_SERIES_X_DEVKIT:
            info.is_xbox = true;
            info.is_xbox_series_x = true;
            info.device_name = "Xbox Series X";
            break;
        case GAMING_DEVICE_DEVICE_ID_XBOX_SERIES_S:
            info.is_xbox = true;
            info.is_xbox_series_s = true;
            info.device_name = "Xbox Series S";
            break;
        case GAMING_DEVICE_DEVICE_ID_XBOX_ONE:
        case GAMING_DEVICE_DEVICE_ID_XBOX_ONE_S:
        case GAMING_DEVICE_DEVICE_ID_XBOX_ONE_X:
        case GAMING_DEVICE_DEVICE_ID_XBOX_ONE_X_DEVKIT:
            info.is_xbox = true;
            info.device_name = "Xbox One";
            break;
        default:
            info.device_name = "Windows UWP";
            break;
        }
    } else {
        info.device_name = "Windows UWP";
    }

    try {
        auto hdmi = Windows::Graphics::Display::Core::HdmiDisplayInformation::GetForCurrentView();
        if (hdmi != nullptr) {
            auto mode = hdmi->GetCurrentDisplayMode();
            if (mode != nullptr) {
                info.width = mode->ResolutionWidthInRawPixels;
                info.height = mode->ResolutionHeightInRawPixels;
                info.refresh_hz = static_cast<float>(mode->RefreshRate);
                info.bits_per_pixel = mode->BitsPerPixel;
                info.hdr_active =
                    (mode->ColorSpace == Windows::Graphics::Display::Core::HdmiDisplayColorSpace::BT2020);
                info.valid = (info.width > 0 && info.height > 0);
                return info;
            }
        }
    } catch (Platform::Exception^) {
    }

    try {
        auto window = Windows::UI::Core::CoreWindow::GetForCurrentThread();
        if (window != nullptr) {
            double scale = 1.0;
            try {
                auto disp = Windows::Graphics::Display::DisplayInformation::GetForCurrentView();
                if (disp != nullptr && disp->RawPixelsPerViewPixel > 0.0) {
                    scale = disp->RawPixelsPerViewPixel;
                }
                auto adv = disp ? disp->GetAdvancedColorInfo() : nullptr;
                if (adv != nullptr) {
                    info.hdr_active =
                        (adv->CurrentAdvancedColorKind ==
                         Windows::Graphics::Display::AdvancedColorKind::HighDynamicRange);
                }
            } catch (Platform::Exception^) {
            }
            const uint32_t w = static_cast<uint32_t>(window->Bounds.Width * scale + 0.5);
            const uint32_t h = static_cast<uint32_t>(window->Bounds.Height * scale + 0.5);
            if (w > 0 && h > 0) {
                info.width = w;
                info.height = h;
                info.valid = true;
            }
        }
    } catch (Platform::Exception^) {
    }

    return info;
}

bool QueryAppMemoryUsage(uint64_t* used_bytes, uint64_t* limit_bytes) noexcept {
    if (!used_bytes || !limit_bytes) return false;
    try {
        *used_bytes = static_cast<uint64_t>(Windows::System::MemoryManager::AppMemoryUsage);
        *limit_bytes = static_cast<uint64_t>(Windows::System::MemoryManager::AppMemoryUsageLimit);
        return *limit_bytes != 0;
    } catch (Platform::Exception^) {
    } catch (...) {
    }
    *used_bytes = 0;
    *limit_bytes = 0;
    return false;
}

void* GetCurrentCoreWindowUnknown() {
    try {
        auto window = Windows::UI::Core::CoreWindow::GetForCurrentThread();
        if (window != nullptr) {
            return reinterpret_cast<void*>(reinterpret_cast<IUnknown*>(window));
        }
    } catch (Platform::Exception^) {
    }
    return nullptr;
}


// --- Preferred game folder --------------------------------------------------------------
bool SavePreferredGameDir(const std::filesystem::path& dir) {
    if (dir.empty()) return false;
    const std::filesystem::path ini = LocalStateFolder() / "pt.ini";
    const std::filesystem::path temporary = LocalStateFolder() / "pt.ini.browser.tmp";
    // pt.ini is a [section] / key=value file owned by the engine's settings writer. Only touch
    // our own [xbox] section: rewrite the file with that section replaced and everything else
    // copied through byte for byte, so no other setting is disturbed.
    std::string text;
    if (std::FILE* f = OpenFileFromApp(ini, "rb")) {
        char buf[4096];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
        std::fclose(f);
    }

    const std::string key = "game_dir=";
    const std::string encoded_dir = PathToUtf8(dir);
    std::string out;
    bool in_xbox = false;
    bool wrote = false;
    size_t pos = 0;
    while (pos < text.size()) {
        const size_t eol = text.find('\n', pos);
        const size_t end = (eol == std::string::npos) ? text.size() : eol;
        const std::string line = text.substr(pos, end - pos);
        const bool is_section = !line.empty() && line.front() == '[';
        if (is_section) {
            if (in_xbox && !wrote) {
                out += key + encoded_dir + "\n";
                wrote = true;
            }
            in_xbox = line.rfind("[xbox]", 0) == 0;
            out += line + "\n";
            if (in_xbox) {
                out += key + encoded_dir + "\n";
                wrote = true;
            }
        } else if (in_xbox && line.rfind(key, 0) == 0) {
            // Replaced by the freshly written key above.
        } else if (!line.empty() || end < text.size()) {
            out += line + "\n";
        }
        pos = (eol == std::string::npos) ? text.size() : eol + 1;
    }
    if (in_xbox && !wrote) {
        out += key + encoded_dir + "\n";
        wrote = true;
    }
    if (!wrote) {
        if (!out.empty() && out.back() != '\n') out += "\n";
        out += "[xbox]\n";
        out += key + encoded_dir + "\n";
    }

    std::FILE* f = OpenFileFromApp(temporary, "wb");
    if (!f) {
        BootLog("browser: could not write temporary preferred-folder settings");
        return false;
    }
    bool ok = std::fwrite(out.data(), 1, out.size(), f) == out.size() && std::fflush(f) == 0;
    const intptr_t native_handle = _get_osfhandle(_fileno(f));
    if (ok && native_handle != -1) ok = FlushFileBuffers(reinterpret_cast<HANDLE>(native_handle)) != FALSE;
    else ok = false;
    if (std::fclose(f) != 0) ok = false;
    if (!ok) {
        DeleteFileFromApp(temporary);
        BootLog("browser: could not flush preferred-folder settings");
        return false;
    }
    if (!MoveFileFromApp(temporary, ini, true)) {
        DeleteFileFromApp(temporary);
        BootLog("browser: could not atomically replace preferred-folder settings");
        return false;
    }
    BootLog("browser: saved preferred game folder " + PathToUtf8(dir));
    return true;
}

std::filesystem::path LoadPreferredGameDir() {
    if (std::FILE* f = OpenFileFromApp(LocalStateFolder() / "pt.ini", "rb")) {
        char buf[4096];
        size_t n;
        std::string text;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
        std::fclose(f);
        bool in_xbox = false;
        size_t pos = 0;
        while (pos < text.size()) {
            const size_t eol = text.find('\n', pos);
            const size_t end = (eol == std::string::npos) ? text.size() : eol;
            const std::string line = text.substr(pos, end - pos);
            if (!line.empty() && line.front() == '[') {
                in_xbox = line.rfind("[xbox]", 0) == 0;
            } else if (in_xbox && line.rfind("game_dir=", 0) == 0) {
                const std::string value = line.substr(9);
                if (!value.empty()) return std::filesystem::u8path(value);
            }
            pos = (eol == std::string::npos) ? text.size() : eol + 1;
        }
    }
    return {};
}

bool DisableXboxLayoutScaling() noexcept {
    try {
        const bool disabled = Windows::UI::ViewManagement::ApplicationViewScaling::TrySetDisableLayoutScaling(true);
        BootLog(disabled ? "UI: Xbox layout scaling disabled" : "UI: Xbox layout scaling request returned false");
        return disabled;
    } catch (Platform::Exception^) {
        BootLog("UI: Xbox layout scaling request threw a WinRT exception");
        return false;
    } catch (...) {
        BootLog("UI: Xbox layout scaling request failed unexpectedly");
        return false;
    }
}

void PumpCoreWindowEvents() {
    try {
        auto window = Windows::UI::Core::CoreWindow::GetForCurrentThread();
        if (window != nullptr && window->Dispatcher != nullptr) {
            window->Dispatcher->ProcessEvents(
                Windows::UI::Core::CoreProcessEventsOption::ProcessAllIfPresent);
        }
    } catch (Platform::Exception^) {
    }
}

std::filesystem::path LocalStateFolder() {
    static const std::filesystem::path cached = []() -> std::filesystem::path {
        try {
            auto folder = Windows::Storage::ApplicationData::Current->LocalFolder;
            if (folder != nullptr && folder->Path != nullptr) {
                return std::filesystem::path(folder->Path->Data());
            }
        } catch (Platform::Exception^) {
        }
        return {};
    }();
    return cached;
}

std::filesystem::path InstalledPackageFolder() {
    static const std::filesystem::path cached = []() -> std::filesystem::path {
        try {
            auto pkg = Windows::ApplicationModel::Package::Current;
            if (pkg != nullptr && pkg->InstalledLocation != nullptr &&
                pkg->InstalledLocation->Path != nullptr) {
                return std::filesystem::path(pkg->InstalledLocation->Path->Data());
            }
        } catch (Platform::Exception^) {
        }
        return {};
    }();
    return cached;
}

} // namespace pt::uwp

extern "C" void pt_xbox_register_back_requested() noexcept {
    try {
        pt::uwp::RegisterBackRequestedHandler();
    } catch (...) {
        pt::uwp::BootLog("SystemNavigationManager BackRequested registration failed unexpectedly");
    }
}

namespace {

int SdlStartupSehFilter(EXCEPTION_POINTERS* info) {
    char message[192];
#if defined(_M_X64)
    const uintptr_t rip = info && info->ContextRecord ? static_cast<uintptr_t>(info->ContextRecord->Rip) : 0;
    const uintptr_t rsp = info && info->ContextRecord ? static_cast<uintptr_t>(info->ContextRecord->Rsp) : 0;
#else
    const uintptr_t rip = info && info->ExceptionRecord ? reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress) : 0;
    const uintptr_t rsp = 0;
#endif
    if (!pt::uwp::BeginSehCrashLog(rsp)) return EXCEPTION_EXECUTE_HANDLER;
    const unsigned long code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
    _snprintf_s(message, sizeof(message), _TRUNCATE,
                "WinMain/SDL_RunApp SEH exception code=0x%08lx RIP=0x%llx RSP=0x%llx stack_bounds=valid",
                code, static_cast<unsigned long long>(rip), static_cast<unsigned long long>(rsp));
    pt::uwp::BootLog(message);
    return EXCEPTION_EXECUTE_HANDLER;
}

int RunSdlAppSeh() {
    __try {
        return SDL_RunApp(0, nullptr, pt_xbox_main, nullptr);
    } __except (SdlStartupSehFilter(GetExceptionInformation())) {
        return 1;
    }
}

} // namespace

extern "C" {
[Platform::MTAThread]
int CALLBACK WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    pt::uwp::BootLog("WinMain enter");
    pt::uwp::RegisterSuspendingHandler();
    pt::uwp::RegisterResumingHandler();
    try {
        pt::uwp::BootLog("SDL_RunApp enter");
        return RunSdlAppSeh();
    } catch (Platform::Exception^ e) {
        char message[512];
        _snprintf_s(message, sizeof(message), _TRUNCATE, "WinMain Platform::Exception HRESULT=0x%08lx",
                    static_cast<unsigned long>(e ? e->HResult : 0));
        pt::uwp::BootLog(message);
    } catch (const std::exception& e) {
        char message[512];
        _snprintf_s(message, sizeof(message), _TRUNCATE, "WinMain std::exception: %s", e.what());
        pt::uwp::BootLog(message);
    } catch (...) {
        pt::uwp::BootLog("WinMain caught unknown exception");
    }
    return 1;
}
}
