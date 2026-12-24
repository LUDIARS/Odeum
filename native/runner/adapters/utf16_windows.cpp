// Domain: remote-runner
// @implements SPEC-ODEUM-RUNNER-MODULES
#ifdef _WIN32
#include "utf16_windows.hpp"
#include <windows.h>
#include <stdexcept>
#include <utility>

namespace odeum::runner {
std::optional<std::wstring> widen_utf8(std::string_view text) {
    if (text.empty()) return std::wstring();
    if (!std::in_range<int>(text.size())) return std::nullopt;
    const int size = static_cast<int>(text.size());
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
    if (n <= 0) return std::nullopt;
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, out.data(), n) != n) return std::nullopt;
    return out;
}

std::string narrow_utf16(std::wstring_view text) {
    if (text.empty()) return {};
    if (!std::in_range<int>(text.size())) throw std::length_error("Text too long for Win32");
    const int size = static_cast<int>(text.size());
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), size, out.data(), n, nullptr, nullptr);
    return out;
}
}
#endif
