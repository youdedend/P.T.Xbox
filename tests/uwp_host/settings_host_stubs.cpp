// Minimal host I/O for exercising the real settings reader/writer on CI.
#include "engine/core/log.h"
#include "engine/platform/os.h"

namespace pt {
void LogWrite(LogLevel, std::string_view) {}
}
namespace pt::os {
FILE* OpenFile(const std::filesystem::path& path, const char* mode) {
    std::wstring wide_mode;
    for (const char* p = mode; *p; ++p) wide_mode.push_back(static_cast<wchar_t>(*p));
    FILE* file = nullptr;
    return _wfopen_s(&file, path.c_str(), wide_mode.c_str()) == 0 ? file : nullptr;
}
}
