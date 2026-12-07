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
#include <unknwn.h>
#include <atomic>
#include <exception>
#include <cwchar>

#include "uwp_platform.h"

#pragma comment(lib, "runtimeobject.lib")

extern "C" int pt_xbox_main(int argc, char** argv);

namespace pt::uwp {

namespace {

Windows::Foundation::EventRegistrationToken g_suspending_token{};

void RegisterSuspendingHandler() {
    try {
        g_suspending_token = Windows::ApplicationModel::Core::CoreApplication::Suspending +=
            ref new Windows::Foundation::EventHandler<Windows::ApplicationModel::SuspendingEventArgs^>(
                [](Platform::Object^, Windows::ApplicationModel::SuspendingEventArgs^ args) {
                    // UWP's lifecycle window is five seconds. Flush the independent boot
                    // breadcrumb first, then complete our deferral promptly rather than
                    // blocking the frame loop or doing removable-media work here.
                    if (args == nullptr || args->SuspendingOperation == nullptr) return;
                    auto deferral = args->SuspendingOperation->GetDeferral();
                    BootLog("PLM Suspending: acquired deferral; synchronous flush bounded well below 5s");
                    deferral->Complete();
                });
        BootLog("PLM Suspending handler registered");
    } catch (Platform::Exception^) {
        BootLog("PLM Suspending handler registration failed");
    }
}

std::string WideToUtf8(const wchar_t* wide) {
    if (!wide || !*wide) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) return {};
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), needed - 1, nullptr, nullptr);
    return out;
}

} // namespace

void BootLogImpl(const char* message) {
    // Keep this path independent of SDL, stdio, and the normal logger: this function is
    // called from WinMain before CoreApplication::Run and from early crash handlers.
    try {
        auto folder = Windows::Storage::ApplicationData::Current->LocalFolder;
        if (folder == nullptr || folder->Path == nullptr) return;
        wchar_t path[MAX_PATH] = {};
        if (wcslen(folder->Path->Data()) + 14 >= _countof(path)) return;
        wcscpy_s(path, folder->Path->Data());
        wcscat_s(path, L"\\pt_boot.log");

        CREATEFILE2_EXTENDED_PARAMETERS ext{};
        ext.dwSize = sizeof(ext);
        ext.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
        HANDLE file = CreateFile2FromAppW(path, FILE_APPEND_DATA | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_ALWAYS, &ext);
        if (file == INVALID_HANDLE_VALUE) return;

        SYSTEMTIME now{};
        GetSystemTime(&now);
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
                if (WriteFile(file, line, static_cast<DWORD>(n), &written, nullptr) && written == static_cast<DWORD>(n)) {
                    FlushFileBuffers(file);
                }
            }
        }
        CloseHandle(file);
    } catch (Platform::Exception^) {
    } catch (...) {
    }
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

void BootLogStep(const char* label) {
    Step(label);
    if (!label) return;
    char line[256];
    _snprintf_s(line, sizeof(line), _TRUNCATE, "%s enter", label);
    BootLog(line);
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

namespace {

int SdlStartupSehFilter(EXCEPTION_POINTERS* info) {
    char message[160];
#if defined(_M_X64)
    const unsigned long long rip = info && info->ContextRecord ? info->ContextRecord->Rip : 0;
#else
    const unsigned long long rip = info && info->ExceptionRecord ? reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress) : 0;
#endif
    const unsigned long code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
    _snprintf_s(message, sizeof(message), _TRUNCATE, "WinMain/SDL_RunApp SEH exception code=0x%08lx RIP=0x%llx", code, rip);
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
