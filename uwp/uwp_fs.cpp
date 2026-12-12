#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <fileapifromapp.h>
#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <format>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

#include "uwp_platform.h"
#include "uwp_pkg_extract.h"
#include "engine/platform/xbox_log_policy.h"

namespace pt::uwp {

namespace {

std::wstring NormalizeWidePath(const std::filesystem::path& path) {
    std::wstring w = path.lexically_normal().wstring();
    std::replace(w.begin(), w.end(), L'/', L'\\');
    return w;
}

bool HasGameFiles(const std::filesystem::path& dir) {
    if (dir.empty() || !DirectoryExistsFromApp(dir)) return false;
    if (FileExistsFromApp(dir / "pt.dat")) return true;
    return FileExistsFromApp(dir / "chunk1.psarc") && FileExistsFromApp(dir / "texture.qar");
}

std::string ToLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string PathUtf8(const std::filesystem::path& p) {
    const std::u8string u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

} // namespace

std::FILE* OpenFileFromApp(const std::filesystem::path& path, const char* mode) {
    if (path.empty() || !mode || !*mode) return nullptr;

    bool read = false;
    bool write = false;
    bool append = false;
    bool plus = false;
    bool binary = false;
    for (const char* p = mode; *p; ++p) {
        switch (*p) {
        case 'r': read = true; break;
        case 'w': write = true; break;
        case 'a': append = true; break;
        case '+': plus = true; break;
        case 'b': binary = true; break;
        default: break;
        }
    }

    DWORD desired_access = 0;
    DWORD creation_disposition = OPEN_EXISTING;
    int osf_flags = binary ? _O_BINARY : _O_TEXT;

    if (read && !plus) {
        desired_access = GENERIC_READ;
        creation_disposition = OPEN_EXISTING;
        osf_flags |= _O_RDONLY;
    } else if (read && plus) {
        desired_access = GENERIC_READ | GENERIC_WRITE;
        creation_disposition = OPEN_EXISTING;
        osf_flags |= _O_RDWR;
    } else if (write && !plus) {
        desired_access = GENERIC_WRITE;
        creation_disposition = CREATE_ALWAYS;
        osf_flags |= _O_WRONLY;
    } else if (write && plus) {
        desired_access = GENERIC_READ | GENERIC_WRITE;
        creation_disposition = CREATE_ALWAYS;
        osf_flags |= _O_RDWR;
    } else if (append && !plus) {
        desired_access = FILE_APPEND_DATA | GENERIC_WRITE;
        creation_disposition = OPEN_ALWAYS;
        osf_flags |= _O_WRONLY | _O_APPEND;
    } else if (append && plus) {
        desired_access = FILE_APPEND_DATA | GENERIC_READ | GENERIC_WRITE;
        creation_disposition = OPEN_ALWAYS;
        osf_flags |= _O_RDWR | _O_APPEND;
    } else {
        return nullptr;
    }

    if ((write || append) && path.has_parent_path()) {
        CreateDirectoriesFromApp(path.parent_path());
    }

    CREATEFILE2_EXTENDED_PARAMETERS ext{};
    ext.dwSize = sizeof(ext);
    ext.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;

    const std::wstring wpath = NormalizeWidePath(path);
    const DWORD share_mode = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    HANDLE handle = CreateFile2FromAppW(wpath.c_str(), desired_access, share_mode, creation_disposition, &ext);
    if (handle == INVALID_HANDLE_VALUE) {
        return nullptr;
    }

    if (append) {
        LARGE_INTEGER zero{};
        SetFilePointerEx(handle, zero, nullptr, FILE_END);
    }

    const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), osf_flags);
    if (fd == -1) {
        CloseHandle(handle);
        return nullptr;
    }

    std::FILE* file = _fdopen(fd, mode);
    if (!file) {
        _close(fd);
        return nullptr;
    }
    return file;
}

bool FileExistsFromApp(const std::filesystem::path& path) {
    if (path.empty()) return false;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const std::wstring wpath = NormalizeWidePath(path);
    if (!GetFileAttributesExFromAppW(wpath.c_str(), GetFileExInfoStandard, &data)) {
        return false;
    }
    return (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirectoryExistsFromApp(const std::filesystem::path& path) {
    if (path.empty()) return false;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const std::wstring wpath = NormalizeWidePath(path);
    if (!GetFileAttributesExFromAppW(wpath.c_str(), GetFileExInfoStandard, &data)) {
        return false;
    }
    return (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool GetFreeSpaceFromApp(const std::filesystem::path& path, uint64_t* available_bytes, uint64_t* total_bytes) {
    if (path.empty()) return false;
    const std::wstring wpath = NormalizeWidePath(path);
    ULARGE_INTEGER available{}, total{}, total_free{};
    if (!GetDiskFreeSpaceExW(wpath.c_str(), &available, &total, &total_free)) return false;
    if (available_bytes) *available_bytes = available.QuadPart;
    if (total_bytes) *total_bytes = total.QuadPart;
    return true;
}

bool CreateDirectoriesFromApp(const std::filesystem::path& path) {
    if (path.empty()) return false;
    const std::filesystem::path norm = path.lexically_normal();
    if (DirectoryExistsFromApp(norm)) return true;

    const std::wstring w = NormalizeWidePath(norm);
    if (w.empty()) return false;
    if (CreateDirectoryFromAppW(w.c_str(), nullptr)) return true;

    DWORD error = GetLastError();
    if (error == ERROR_ALREADY_EXISTS) return DirectoryExistsFromApp(norm);
    if (error != ERROR_PATH_NOT_FOUND) return false;

    // AppContainer can report ACCESS_DENIED when asked to walk/create from a protected
    // drive root. Recurse only when the API explicitly says an intermediate parent is
    // missing; existing LocalState/package/USB roots are never recreated or traversed.
    const std::filesystem::path parent = norm.parent_path();
    if (parent.empty() || parent == norm) return false;
    if (parent == parent.root_path() && !DirectoryExistsFromApp(parent)) return false;
    if (!CreateDirectoriesFromApp(parent)) return false;
    if (CreateDirectoryFromAppW(w.c_str(), nullptr)) return true;
    error = GetLastError();
    return error == ERROR_ALREADY_EXISTS && DirectoryExistsFromApp(norm);
}

bool CopyFileFromApp(const std::filesystem::path& src, const std::filesystem::path& dst) {
    if (src.empty() || dst.empty()) return false;
    if (dst.has_parent_path()) {
        CreateDirectoriesFromApp(dst.parent_path());
    }
    const std::wstring wsrc = NormalizeWidePath(src);
    const std::wstring wdst = NormalizeWidePath(dst);
    return CopyFileFromAppW(wsrc.c_str(), wdst.c_str(), FALSE) != FALSE;
}

bool DeleteFileFromApp(const std::filesystem::path& path) {
    if (path.empty()) return false;
    const std::wstring wpath = NormalizeWidePath(path);
    if (DeleteFileFromAppW(wpath.c_str())) {
        return true;
    }
    return GetLastError() == ERROR_FILE_NOT_FOUND;
}

bool MoveFileFromApp(const std::filesystem::path& src, const std::filesystem::path& dst, bool replace_existing) {
    if (src.empty() || dst.empty()) return false;
    if (dst.has_parent_path()) {
        CreateDirectoriesFromApp(dst.parent_path());
    }
    const std::wstring wsrc = NormalizeWidePath(src);
    const std::wstring wdst = NormalizeWidePath(dst);
    if (FileExistsFromApp(dst)) {
        if (!replace_existing) return false;
        // ReplaceFileFromApp is the AppContainer-safe atomic replacement API. Never
        // delete the old file first: a failed replacement must leave the last good save.
        return ReplaceFileFromAppW(wdst.c_str(), wsrc.c_str(), nullptr, 0, nullptr, nullptr) != FALSE;
    }
    // Same-volume rename is atomic. Avoid the old copy/delete fallback, which exposed
    // truncated settings when power was lost during the copy.
    return MoveFileFromAppW(wsrc.c_str(), wdst.c_str()) != FALSE;
}

std::vector<std::filesystem::path> ListDirectoryFromApp(const std::filesystem::path& dir, bool* out_dirs_only) {
    std::vector<std::filesystem::path> entries;
    if (dir.empty()) return entries;

    std::wstring pattern = NormalizeWidePath(dir);
    if (!pattern.empty() && pattern.back() != L'\\') {
        pattern.push_back(L'\\');
    }
    pattern.push_back(L'*');

    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileExFromAppW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) {
        return entries;
    }

    const bool dirs_only = out_dirs_only && *out_dirs_only;
    do {
        if (std::wcscmp(fd.cFileName, L".") == 0 || std::wcscmp(fd.cFileName, L"..") == 0) {
            continue;
        }
        const bool is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (dirs_only && !is_dir) continue;
        entries.push_back(dir / fd.cFileName);
    } while (FindNextFileW(h, &fd));

    FindClose(h);
    return entries;
}


// --- Bounded recursive discovery ---------------------------------------------------------
// Anchors are the roots a dev-mode console actually receives files in. DevelopmentFiles is
// listed first because Xbox Device Portal drops uploads there.
namespace {

bool LooksLikeGameDir(const std::filesystem::path& dir) {
    if (dir.empty() || !DirectoryExistsFromApp(dir)) return false;
    if (FileExistsFromApp(dir / "pt.dat")) return true;
    return FileExistsFromApp(dir / "chunk1.psarc") && FileExistsFromApp(dir / "texture.qar");
}

bool HasPkgHere(const std::filesystem::path& dir) {
    for (const auto& entry : ListDirectoryFromApp(dir)) {
        if (ToLowerAscii(PathUtf8(entry.extension())) == ".pkg" && FileExistsFromApp(entry)) return true;
    }
    return false;
}

// Breadth-first, so the shallowest (most likely) layout wins and the search stays cheap.
void ScanAnchor(const std::filesystem::path& anchor, const std::string& label, int max_depth,
                const std::atomic<bool>* cancel, std::vector<GameDirCandidate>* out,
                std::vector<std::filesystem::path>* seen) {
    if (anchor.empty() || !DirectoryExistsFromApp(anchor)) return;
    std::vector<std::pair<std::filesystem::path, int>> queue{{anchor, 0}};
    size_t guard = 0;
    while (!queue.empty() && guard++ < 4000) {
        if (cancel && cancel->load(std::memory_order_acquire)) return;
        const std::filesystem::path dir = queue.front().first;
        const int depth = queue.front().second;
        queue.erase(queue.begin());

        bool already_seen = false;
        for (const auto& visited : *seen) {
            if (visited == dir) {
                already_seen = true;
                break;
            }
        }
        if (already_seen) continue;
        seen->push_back(dir);

        if (LooksLikeGameDir(dir)) {
            out->push_back(GameDirCandidate{dir, label, false});
            BootLog("bootstrap scan: candidate (extracted) " + PathUtf8(dir) + " from " + label);
            continue;
        }
        if (depth < max_depth) {
            for (const auto& child : ListDirectoryFromApp(dir)) {
                if (DirectoryExistsFromApp(child)) queue.emplace_back(child, depth + 1);
            }
        } else if (depth == 0 && HasPkgHere(dir)) {
            out->push_back(GameDirCandidate{dir, label, true});
            BootLog("bootstrap scan: candidate (.pkg) " + PathUtf8(dir) + " from " + label);
        }
    }
}

}  // namespace

std::vector<GameDirCandidate> ScanForGameData(int max_depth, const std::atomic<bool>* cancel) {
    std::vector<GameDirCandidate> found;
    std::vector<std::filesystem::path> seen;
    Step("worker: recursive game-data scan");
    const std::filesystem::path local_state = LocalStateFolder();
    const std::filesystem::path installed = InstalledPackageFolder();
    BootLog("bootstrap scan: recursive scan depth=" + std::to_string(max_depth) + " LocalState=" + PathUtf8(local_state) +
            " InstalledLocation=" + PathUtf8(installed));

    ScanAnchor(local_state / "game", "LocalState\\game", 0, cancel, &found, &seen);
    if (!found.empty()) return found;
    ScanAnchor(installed / "game", "InstalledLocation\\game", 0, cancel, &found, &seen);
    if (!found.empty()) return found;

    for (wchar_t drive = L'D'; drive <= L'Z'; ++drive) {
        if (cancel && cancel->load(std::memory_order_acquire)) break;
        wchar_t root_buf[4] = {drive, L':', L'\\', L'\0'};
        const std::filesystem::path root(root_buf);
        if (!DirectoryExistsFromApp(root)) continue;
        // DevelopmentFiles first: that is where Device Portal puts "Development Files".
        ScanAnchor(root / "DevelopmentFiles", PathUtf8(root / "DevelopmentFiles"), max_depth, cancel, &found, &seen);
        ScanAnchor(root, PathUtf8(root), max_depth, cancel, &found, &seen);
    }

    // A .pkg found anywhere still counts: extraction lands in LocalState\game.
    if (found.empty()) {
        ScanAnchor(local_state, "LocalState", 1, cancel, &found, &seen);
    }
    BootLog("bootstrap scan: recursive scan found " + std::to_string(found.size()) + " candidate(s)");
    return found;
}

BootstrapResult BootstrapGameAssets(const BootstrapProgressFn& on_progress, const std::atomic<bool>* cancel) {
    // This runs on its own worker thread right after "boot: audio devices": the SEH report's
    // last_step tells this scan apart from the frame loop if the process faults here.
    Step("worker: bootstrap asset scan (LocalState/USB)");
    BootstrapResult res{};
    auto report = [&](std::string stage, std::string detail, uint64_t done = 0, uint64_t total = 0) {
        if (on_progress) {
            on_progress(BootstrapProgress{std::move(stage), std::move(detail), done, total});
        }
    };
    // Progress used to live only in the mutex-protected struct the status screen reads, so a
    // scan that found nothing produced a silent 60 FPS black screen for minutes with no way to
    // tell "still looking" from "stuck". Every probe now leaves a line in pt_boot.log.
    auto scanlog = [](std::string text, auto&&... parts) {
        std::string line = "bootstrap scan: ";
        line += text;
        auto append = [&line](const auto& part) {
            using T = std::decay_t<decltype(part)>;
            line += ' ';
            if constexpr (std::is_same_v<T, std::filesystem::path>) {
                line += PathUtf8(part);
            } else {
                line += part;
            }
        };
        (append(parts), ...);
        BootLog(line);
    };
    BootLog(std::string("bootstrap scan: start; LocalState=") + PathUtf8(LocalStateFolder()) +
            " InstalledLocation=" + PathUtf8(InstalledPackageFolder()));

    const std::filesystem::path local_state = LocalStateFolder();
    const std::filesystem::path installed = InstalledPackageFolder();

    // 1. Check already-extracted LocalState\game or LocalState root or InstalledLocation\game.
    report("Checking installed game files...", PathUtf8(local_state / "game"));
    const std::pair<std::filesystem::path, const char*> direct_candidates[] = {
        {local_state / "game", "LocalState\\game"},
        {local_state, "LocalState"},
        {installed / "game", "InstalledLocation\\game"},
    };
    for (const auto& [cand, desc] : direct_candidates) {
        if (HasGameFiles(cand)) {
            res.ok = true;
            res.game_dir = cand;
            res.source_description = desc;
            scanlog("found game files in", cand, desc);
            return res;
        }
        scanlog("no game files in", cand, desc);
    }

    // 2. Check removable USB drives (D:\ .. Z:\) for pre-extracted P.T. folders.
    std::vector<std::filesystem::path> pkg_candidates;
    for (const auto& entry : ListDirectoryFromApp(local_state)) {
        if (ToLowerAscii(PathUtf8(entry.extension())) == ".pkg" && FileExistsFromApp(entry)) {
            pkg_candidates.push_back(entry);
        }
    }
    for (const auto& entry : ListDirectoryFromApp(local_state / "pkg")) {
        if (ToLowerAscii(PathUtf8(entry.extension())) == ".pkg" && FileExistsFromApp(entry)) {
            pkg_candidates.push_back(entry);
        }
    }

    scanlog("LocalState .pkg candidates", local_state, std::to_string(pkg_candidates.size()) + " found");
    uint32_t drives_seen = 0;
    for (wchar_t drive = L'D'; drive <= L'Z'; ++drive) {
        if (cancel && cancel->load(std::memory_order_acquire)) {
            res.error_message = "Cancelled.";
            return res;
        }
        wchar_t root_buf[4] = {drive, L':', L'\\', L'\0'};
        const std::filesystem::path root(root_buf);
        if (!DirectoryExistsFromApp(root)) continue;
        ++drives_seen;

        // D:\DevelopmentFiles is where Xbox Device Portal puts the "Development Files" a dev-mode
        // console can browse; landmine Gate B requires it be searched, and it is the most likely
        // place a P.T. package is dropped rather than LocalState.
        const std::filesystem::path usb_dirs[] = {
            root / "DevelopmentFiles" / "PT" / "game",
            root / "DevelopmentFiles" / "PT",
            root / "DevelopmentFiles" / "CUSA01127",
            root / "DevelopmentFiles",
            root / "PT" / "game",
            root / "PT",
            root / "CUSA01127",
            root / "game",
            root,
        };
        for (const auto& d : usb_dirs) {
            if (HasGameFiles(d)) {
                // Copy USB game files into fast internal Xbox NVMe LocalState\game if not already copied.
                const std::filesystem::path dest_game = local_state / "game";
                scanlog("copying game files to internal SSD from", d, "destination LocalState\\game");
                CreateDirectoriesFromApp(dest_game);
                const auto usb_files = ListDirectoryFromApp(d);
                scanlog("copy source listing", d, std::to_string(usb_files.size()) + " entr(ies)");
                uint64_t idx = 0;
                for (const auto& f : usb_files) {
                    if (cancel && cancel->load(std::memory_order_acquire)) {
                        res.error_message = "Cancelled.";
                        return res;
                    }
                    if (FileExistsFromApp(f)) {
                        // Do not import an old session log as if it belonged to this run.
                        if (pt::xbox::IsDiagnosticFile(PathUtf8(f.filename()))) { ++idx; continue; }
                        report("Copying P.T. game files from USB to internal SSD...", PathUtf8(f.filename()), idx,
                               usb_files.size());
                        // One line per file: a copy that stalls on a slow/stuck USB device shows
                        // exactly which file it stopped on instead of a silent 60 FPS wait.
                        const auto started = std::chrono::steady_clock::now();
                        const bool copied = CopyFileFromApp(f, dest_game / f.filename());
                        const double seconds =
                            std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
                        std::string line = "bootstrap scan: copy ";
                        line += copied ? "ok " : "FAILED ";
                        line += PathUtf8(f.filename());
                        std::error_code size_ec;
                        const auto bytes = std::filesystem::file_size(f, size_ec);
                        line += std::format(" {:.1f} MB in {:.2f} s", size_ec ? 0.0 : bytes / (1024.0 * 1024.0), seconds);
                        BootLog(line);
                    } else if (DirectoryExistsFromApp(f)) {
                        for (const auto& sub_f : ListDirectoryFromApp(f)) {
                            if (FileExistsFromApp(sub_f)) {
                                CopyFileFromApp(sub_f, dest_game / f.filename() / sub_f.filename());
                            }
                        }
                    }
                    ++idx;
                }
                if (HasGameFiles(dest_game)) {
                    res.ok = true;
                    res.game_dir = dest_game;
                    res.source_description = "Copied from USB to LocalState\\game";
                    return res;
                }
                res.ok = true;
                res.game_dir = d;
                res.source_description = "USB drive " + PathUtf8(d);
                return res;
            }
        }

        for (const auto& sub : {root, root / "PT", root / "DevelopmentFiles"}) {
            for (const auto& entry : ListDirectoryFromApp(sub)) {
                if (ToLowerAscii(PathUtf8(entry.extension())) == ".pkg" && FileExistsFromApp(entry)) {
                    pkg_candidates.push_back(entry);
                    scanlog("queued .pkg for extraction", entry);
                }
            }
        }
        scanlog("scanned drive", root, "no game files");
    }
    scanlog("drive scan finished", std::to_string(drives_seen) + " drive(s) present",
            std::to_string(pkg_candidates.size()) + " .pkg candidate(s)");

    // 3. If a PS4 fPKG (.pkg) was found in LocalState or USB, extract it in-process to LocalState\game.
    if (!pkg_candidates.empty()) {
        Step("worker: PS4 fPKG extraction to LocalState\\game");
        const std::filesystem::path& pkg_path = pkg_candidates.front();
        const std::filesystem::path dest_game = local_state / "game";
        CreateDirectoriesFromApp(dest_game);

        PkgExtractIo io{};
        io.open_file = &OpenFileFromApp;
        io.create_directories = &CreateDirectoriesFromApp;

        std::string extract_error;
        const bool ok = ExtractPs4Pkg(
            pkg_path, dest_game,
            [&](const PkgExtractProgress& p) {
                report("Extracting PS4 PKG to internal SSD...",
                       p.current_file.empty() ? PathUtf8(pkg_path.filename()) : p.current_file,
                       p.bytes_written, p.bytes_total);
            },
            extract_error, cancel, &io);

        if (ok && HasGameFiles(dest_game)) {
            res.ok = true;
            res.game_dir = dest_game;
            res.source_description = "Extracted from " + PathUtf8(pkg_path.filename());
            return res;
        }
        res.error_message = extract_error.empty()
                                ? "PKG extraction finished, but chunk1.psarc / texture.qar were not found in the archive."
                                : ("PKG extraction error: " + extract_error);
        return res;
    }

    // 4. Nothing at the shallow anchors: walk LocalState, every drive, and every
    //    DevelopmentFiles up to 3 levels. This is what finds E:\PT, E:\XStation\..., or
    //    D:\DevelopmentFiles\<anything>, so the user never has to copy 1.3 GB into LocalState\game.
    report("Searching USB drives and DevelopmentFiles...", "up to 3 folders deep");
    const std::vector<GameDirCandidate> deep = ScanForGameData(3, cancel);
    if (!deep.empty()) {
        const GameDirCandidate& best = deep.front();
        if (!best.has_pkg) {
            res.ok = true;
            res.game_dir = best.game_dir;
            res.source_description = best.source + " (found by deep scan)";
            return res;
        }
        // A .pkg found by the deep scan: extract it like the shallow path does.
        if (pkg_candidates.empty()) pkg_candidates.push_back(best.game_dir);
    }

    if (!pkg_candidates.empty()) {
        Step("worker: PS4 fPKG extraction to LocalState\\game");
        const std::filesystem::path& pkg_path = pkg_candidates.front();
        const std::filesystem::path dest_game = local_state / "game";
        CreateDirectoriesFromApp(dest_game);
        PkgExtractIo io{};
        io.open_file = &OpenFileFromApp;
        io.create_directories = &CreateDirectoriesFromApp;
        std::string extract_error;
        const bool ok = ExtractPs4Pkg(
            pkg_path, dest_game,
            [&](const PkgExtractProgress& p) {
                report("Extracting PS4 PKG to internal SSD...",
                       p.current_file.empty() ? PathUtf8(pkg_path.filename()) : p.current_file, p.bytes_written, p.bytes_total);
            },
            extract_error, cancel, &io);
        if (ok && HasGameFiles(dest_game)) {
            res.ok = true;
            res.game_dir = dest_game;
            res.source_description = "Extracted from " + PathUtf8(pkg_path.filename()) + " (deep scan)";
            return res;
        }
        res.error_message = extract_error.empty() ? "PKG extraction found no chunk1.psarc / texture.qar." : extract_error;
        return res;
    }

    res.error_message = "No P.T. game files or .pkg package found in LocalState, USB drives, or DevelopmentFiles.";
    BootLog("bootstrap scan: NOTHING FOUND - waiting for the user to upload game files to LocalState "
            "(LocalState\\game with chunk1.psarc + texture.qar, or a .pkg) or to a USB/DevelopmentFiles drive");
    return res;
}

} // namespace pt::uwp
