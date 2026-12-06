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
#include <gamingdeviceinformation.h>
#include <unknwn.h>

#include "uwp_platform.h"

#pragma warning(disable : 4447)
#pragma comment(lib, "runtimeobject.lib")

extern "C" int pt_xbox_main(int argc, char** argv);

namespace pt::uwp {

namespace {

std::string WideToUtf8(const wchar_t* wide) {
    if (!wide || !*wide) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) return {};
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), needed - 1, nullptr, nullptr);
    return out;
}

} // namespace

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

[Platform::MTAThread]
int main(Platform::Array<Platform::String^>^) {
    SDL_SetMainReady();
    return SDL_RunApp(0, nullptr, pt_xbox_main, nullptr);
}
