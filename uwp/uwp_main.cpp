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
#include <windows.storage.pickers.h>
#include <shobjidl.h>
#include <unknwn.h>
#include <atomic>
#include <cstdio>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <string>
#include <system_error>

#include "uwp_platform.h"

#pragma comment(lib, "runtimeobject.lib")

extern "C" int pt_xbox_main(int argc, char** argv);

namespace pt::uwp {

namespace {

// IWindowNative (from windows.ui.xaml.hosting.h, declared here to avoid pulling XAML into a
// CoreWindow app). The console's CoreWindow and FolderPicker both support it.
struct __declspec(uuid("EECDBF0E-BAE9-4CB6-A68E-9598E1CB57BB")) IWindowNativeLocal : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_WindowHandle(HWND* value) = 0;
};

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


// --- Folder picker + preferred game folder ------------------------------------------------
// Xbox has no desktop shell; the WinRT FolderPicker must be brokered through the app's
// CoreWindow and awaited with the dispatcher pumped, or the console shows nothing and the
// call never returns. Awaiting synchronously on the UI thread would deadlock, so this runs the
// picker with a bounded wait and pumps CoreWindow events while waiting.
std::filesystem::path PickGameFolder(std::string* error) {
    std::filesystem::path result;
    auto fail = [error](const char* why) {
        if (error) *error = why;
        BootLog(std::string("picker: ") + why);
        return std::filesystem::path{};
    };
    try {
        auto window = Windows::UI::Core::CoreWindow::GetForCurrentThread();
        if (window == nullptr) {
            return fail("no CoreWindow on this thread");
        }
        auto picker = ref new Windows::Storage::Pickers::FolderPicker();
        picker->SuggestedStartLocation = Windows::Storage::Pickers::PickerLocationId::DocumentsLibrary;
        picker->FileTypeFilter->Append("*");
        // FolderPicker is a WinRT object with no window of its own: on UWP it must be told which
        // window owns the modal UI through IInitializeWithWindow (there is no C++/CX member for
        // it). Without this the console shows nothing and PickSingleFolderAsync never completes.
        {
            IInitializeWithWindow* init = nullptr;
            HRESULT hr = reinterpret_cast<IUnknown*>(picker)->QueryInterface(IID_PPV_ARGS(&init));
            if (FAILED(hr) || init == nullptr) {
                return fail("FolderPicker does not support IInitializeWithWindow");
            }
            // IInitializeWithWindow wants the CoreWindow's HWND, not its IUnknown. The console's
            // CoreWindow exposes IWindowNative for that; without it the picker never appears.
            HWND hwnd = nullptr;
            IWindowNativeLocal* native = nullptr;
            HRESULT hwnd_hr = reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&native));
            if (SUCCEEDED(hwnd_hr) && native != nullptr) {
                hwnd_hr = native->get_WindowHandle(&hwnd);
                native->Release();
            }
            if (FAILED(hwnd_hr) || hwnd == nullptr) {
                init->Release();
                return fail("could not get the CoreWindow HWND for the folder picker");
            }
            hr = init->Initialize(hwnd);
            init->Release();
            if (FAILED(hr)) {
                return fail("IInitializeWithWindow::Initialize failed");
            }
        }

        auto operation = picker->PickSingleFolderAsync();
        if (operation == nullptr) {
            return fail("PickSingleFolderAsync returned no operation");
        }
        // Wait with the dispatcher pumped. The console shows the picker as a system overlay.
        const uint32_t started = GetTickCount();
        while (operation->Status == Windows::Foundation::AsyncStatus::Started) {
            PumpCoreWindowEvents();
            Sleep(16);
            if (GetTickCount() - started > 120000) {  // 2 minutes: the user may be browsing USB
                operation->Cancel();
                return fail("folder picker timed out after 120 s");
            }
        }
        if (operation->Status != Windows::Foundation::AsyncStatus::Completed) {
            return fail(operation->Status == Windows::Foundation::AsyncStatus::Canceled ? "folder picker cancelled"
                                                                                        : "folder picker failed");
        }
        auto folder = operation->GetResults();
        if (folder == nullptr || folder->Path == nullptr) {
            return fail("folder picker returned no folder");
        }
        result = std::filesystem::path(folder->Path->Data());
        BootLog("picker: chose " + result.string());
    } catch (Platform::Exception^ e) {
        // HRESULT is the only reliably marshallable detail without pulling in more WinRT.
        char why[128];
        _snprintf_s(why, sizeof(why), _TRUNCATE, "folder picker threw HRESULT 0x%08lX", static_cast<unsigned long>(e->HResult));
        return fail(why);
    } catch (...) {
        return fail("folder picker threw an unknown exception");
    }
    return result;
}

bool SavePreferredGameDir(const std::filesystem::path& dir) {
    if (dir.empty()) return false;
    const std::filesystem::path ini = LocalStateFolder() / "pt.ini";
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
    std::string out;
    bool in_xbox = false;
    bool wrote = false;
    size_t pos = 0;
    while (pos < text.size()) {
        const size_t eol = text.find('\n', pos);
        const size_t end = (eol == std::string::npos) ? text.size() : eol;
        std::string line = text.substr(pos, end - pos);
        const bool is_section = !line.empty() && line.front() == '[';
        if (is_section) {
            if (in_xbox && !wrote) {
                out += key + dir.string() + "\n";
                wrote = true;
            }
            in_xbox = line.rfind("[xbox]", 0) == 0;
            if (in_xbox) {
                out += line + "\n";
                out += key + dir.string() + "\n";
                wrote = true;
            } else {
                out += line + "\n";
            }
        } else if (in_xbox && line.rfind(key, 0) == 0) {
            // replaced by the freshly written key above
        } else {
            if (!line.empty() || end < text.size()) out += line + "\n";
        }
        pos = (eol == std::string::npos) ? text.size() : eol + 1;
    }
    if (in_xbox && !wrote) {
        out += key + dir.string() + "\n";
        wrote = true;
    }
    if (!wrote) {
        if (!out.empty() && out.back() != '\n') out += "\n";
        out += "[xbox]\n";
        out += key + dir.string() + "\n";
    }

    std::FILE* f = OpenFileFromApp(ini, "wb");
    if (!f) {
        BootLog("picker: could not write " + ini.string());
        return false;
    }
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    BootLog("picker: saved preferred game folder to " + ini.string());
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
                if (!value.empty()) return std::filesystem::path(value);
            }
            pos = (eol == std::string::npos) ? text.size() : eol + 1;
        }
    }
    return {};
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
