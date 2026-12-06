#include "engine/core/resource_path.h"

#include <SDL3/SDL.h>

#ifdef PT_XBOX_UWP
#include "uwp_platform.h"
#endif

#ifdef __APPLE__
#include <mach-o/dyld.h>

#include <vector>
#endif

namespace pt {

std::filesystem::path ExecutableDir() {
#ifdef PT_XBOX_UWP
    const std::filesystem::path installed = uwp::InstalledPackageFolder();
    if (!installed.empty()) return installed;
    const char* base = SDL_GetBasePath();
    return base ? std::filesystem::path(reinterpret_cast<const char8_t*>(base)) : std::filesystem::path{};
#else
    const char* base = SDL_GetBasePath();
    return base ? std::filesystem::path(reinterpret_cast<const char8_t*>(base)) : std::filesystem::current_path();
#endif
}

#ifdef __APPLE__
std::filesystem::path ExecutablePath() {
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buffer(size + 1, '\0');
    if (_NSGetExecutablePath(buffer.data(), &size) != 0) return {};
    std::error_code ec;
    const std::filesystem::path path = std::filesystem::weakly_canonical(std::filesystem::path(buffer.data()), ec);
    return ec ? std::filesystem::path(buffer.data()) : path;
}
#endif

std::filesystem::path ResourceDir(std::string_view name, const std::filesystem::path& build_dir) {
#ifdef PT_XBOX_UWP
    const std::filesystem::path local = ExecutableDir() / name;
    if (uwp::DirectoryExistsFromApp(local)) {
        return local;
    }
    const std::filesystem::path user_override = uwp::LocalStateFolder() / name;
    if (uwp::DirectoryExistsFromApp(user_override)) {
        return user_override;
    }
    return local;
#else
    std::error_code ec;
    const std::filesystem::path local = ExecutableDir() / name;
    if (std::filesystem::is_directory(local, ec)) {
        return local;
    }
    return build_dir;
#endif
}

}
