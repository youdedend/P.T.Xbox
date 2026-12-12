#pragma once
#include <algorithm>
#include <cwctype>
#include <string>
#include <string_view>

namespace pt::xbox {
inline bool PathInside(std::wstring path, std::wstring folder) {
    const auto normalize = [](std::wstring& v) {
        std::replace(v.begin(), v.end(), L'/', L'\\');
        std::transform(v.begin(), v.end(), v.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        while (v.size() > 3 && v.back() == L'\\') v.pop_back();
    };
    normalize(path); normalize(folder);
    return !folder.empty() && path.size() >= folder.size() && path.compare(0, folder.size(), folder) == 0 &&
           (path.size() == folder.size() || folder.back() == L'\\' || path[folder.size()] == L'\\');
}
inline bool IsDiagnosticFile(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c);
    });
    return name == "pt.log" || name == "pt.prev.log" || name == "pt-previous.log" || name == "pt-export.log" ||
           name == "pt_boot.log" || name == "pt_boot.prev.log" || name == "pt_boot-export.log";
}
}
