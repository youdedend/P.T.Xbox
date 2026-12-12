#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace pt::uwp {

struct HdmiDisplayModeInfo {
    uint32_t width = 1920;
    uint32_t height = 1080;
    float refresh_hz = 60.0f;
    uint32_t bits_per_pixel = 24;
    bool hdr_active = false;
    bool hdr10_supported = false;
    bool is_xbox = false;
    bool is_xbox_series_x = false;
    bool is_xbox_series_s = false;
    std::string device_name;
    bool valid = false;
};

// Queries Windows::Graphics::Display::Core::HdmiDisplayInformation + GetGamingDeviceModelInformation.
// Safe to call from pure C++20 translation units (implemented in uwp/uwp_main.cpp).
HdmiDisplayModeInfo GetHdmiDisplayMode();

// Reads the UWP process budget and current usage (bytes) through Windows::System::MemoryManager.
bool QueryAppMemoryUsage(uint64_t* used_bytes, uint64_t* limit_bytes) noexcept;

// Returns CoreWindow::GetForCurrentThread() as an unowned IUnknown* (void*), or nullptr if unavailable.
void* GetCurrentCoreWindowUnknown();

// Request native Xbox layout scaling on the CoreWindow UI thread; false if unavailable.
bool DisableXboxLayoutScaling() noexcept;

// Pumps pending CoreWindow::Dispatcher events on the UI thread (ProcessAllIfPresent).
void PumpCoreWindowEvents();

struct BootLogStatus { bool started; uint32_t error; uint32_t rotation_error; };
BootLogStatus GetBootLogStatus() noexcept;

// Writable UWP LocalState folder (ApplicationData::Current->LocalFolder->Path).
std::filesystem::path LocalStateFolder();

// Read-only MSIX package root folder (Package::Current->InstalledLocation->Path).
std::filesystem::path InstalledPackageFolder();

// AppContainer-brokered file open (CreateFile2FromAppW + _open_osfhandle + _fdopen), supporting LocalState,
// InstalledLocation, and removable USB drives (D:\, E:\, F:\, ...) under removableStorage / broadFileSystemAccess.
std::FILE* OpenFileFromApp(const std::filesystem::path& path, const char* mode);
bool FileExistsFromApp(const std::filesystem::path& path);
bool DirectoryExistsFromApp(const std::filesystem::path& path);
bool GetFreeSpaceFromApp(const std::filesystem::path& path, uint64_t* available_bytes, uint64_t* total_bytes);
bool CreateDirectoriesFromApp(const std::filesystem::path& path);
bool CopyFileFromApp(const std::filesystem::path& src, const std::filesystem::path& dst);
bool DeleteFileFromApp(const std::filesystem::path& path);
bool MoveFileFromApp(const std::filesystem::path& src, const std::filesystem::path& dst, bool replace_existing = true);
std::vector<std::filesystem::path> ListDirectoryFromApp(const std::filesystem::path& dir, bool* out_dirs_only = nullptr);

struct BootstrapProgress {
    std::string stage;
    std::string detail;
    uint64_t done = 0;
    uint64_t total = 0;
};

using BootstrapProgressFn = std::function<void(const BootstrapProgress&)>;

struct BootstrapResult {
    bool ok = false;
    std::filesystem::path game_dir;
    std::string source_description;
    std::string error_message;
};

// A game-data folder found by a scan, with enough context to show the user where it came from.
struct GameDirCandidate {
    std::filesystem::path game_dir;
    std::string source;      // human readable origin, e.g. "USB E:\PT" or "LocalState\\game"
    bool has_pkg = false;    // a PS4 .pkg lives here (extraction needed) rather than extracted files
};

// Breadth-first scan of the places P.T. data actually lands on a dev-mode console, to a bounded
// depth: LocalState (and LocalState\game), D:\..Z: roots, and every drive's DevelopmentFiles
// folder (where Xbox Device Portal puts uploads). Reports anchors such as E:\PT, E:\XStation,
// E:\game, E:\<anything>\<game> so the user never has to copy 1.3 GB into LocalState\game.
// `max_depth` counts directory levels below each anchor (3 is enough for the usual layouts).
std::vector<GameDirCandidate> ScanForGameData(int max_depth = 3, const std::atomic<bool>* cancel = nullptr);

// Persist the selected game-data folder in pt.ini via a same-volume atomic replacement so a
// rescan is not needed on next boot. Returns false if the update could not be committed.
bool SavePreferredGameDir(const std::filesystem::path& dir);
std::filesystem::path LoadPreferredGameDir();

// Discovers extracted P.T. game data in LocalState\game or removable USB drives (E:\PT, E:\CUSA01127, E:\, D:\, ...),
// or extracts a PS4 fPKG (.pkg) from USB/LocalState into LocalState\game using the in-process C++20 extractor.
// Designed to run on a background worker thread AFTER CoreWindow activation and D3D12 first-frame present.
BootstrapResult BootstrapGameAssets(const BootstrapProgressFn& on_progress, const std::atomic<bool>* cancel = nullptr);

// TCP log server on ports 9000-9009 for live tailing from PC over LAN in Release/Retail Dev Mode builds.
bool StartNetLogServer(uint16_t* out_bound_port = nullptr);
void StopNetLogServer();
uint16_t NetLogBoundPort();
void BroadcastNetLog(std::string_view line);

// Write-through boot milestone log to LocalState\pt_boot.log.
// Implemented in uwp/uwp_main.cpp with CreateFile2FromAppW + WriteFile + FlushFileBuffers
// (open-append-write-flush-close per call, a few KB, <5 ms, safe before SDL/D3D12 and
// from SEH handlers). Never throws and never crashes the caller: all WinRT, file, and
// SEH failures are swallowed. Safe to call from WinMain (before SDL_RunApp) and from
// RunXboxUwpMain milestones (SDL_Init, GetHdmiDisplayMode, SDL_CreateWindow,
// GetCurrentCoreWindowUnknown, D3D12 device, CreateSwapChainForCoreWindow, Frame 0).
void BootLog(const char* message);

// Milliseconds since the Unix epoch, from GetSystemTimePreciseAsFileTime. Used by the Safe Mode
// guard to measure how long the previous session ran before Safe Mode latches; a console session
// usually ends outside our shutdown path, so wall-clock is the only evidence available.
int64_t NowUtcMillis();
inline void BootLog(const std::string& message) { BootLog(message.c_str()); }

// Last startup step, as a constant string literal, for the SEH report. Every step is also
// written to LocalState\pt_boot.log by BootLogStep so a crash after "audio devices" names
// the phase it happened in even when the failure is outside our own code.
// Step avoids temporaries on purpose: it takes a literal, keeps only the pointer (no
// allocation, no copy, no lock) and can be called from any thread, the frame loop, and a
// faulting process.
void Step(const char* label) noexcept;
const char* LastStep() noexcept;
// Enter the one-shot SEH breadcrumb handler only when the faulting x64 RSP is inside
// the current thread's TEB stack bounds. A recursive fault is suppressed as well.
bool BeginSehCrashLog(uintptr_t rsp) noexcept;
// Logs "<label> enter" (flushed) and records it as the current step.
void BootLogStep(const char* label);

} // namespace pt::uwp
