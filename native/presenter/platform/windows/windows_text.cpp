// Domain: live-presenter
#include "windows_text.hpp"
#include <windows.h>
#include <stdexcept>
#include <utility>

namespace odeum::presenter::windows {
std::wstring widen(std::string_view utf8) {
    if (utf8.empty()) return {};
    if (!std::in_range<int>(utf8.size())) throw std::length_error("Text too long for Win32");
    const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), size);
    return wide;
}

std::string narrow(std::wstring_view wide) {
    if (wide.empty()) return {};
    if (!std::in_range<int>(wide.size())) throw std::length_error("Text too long for Win32");
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string utf8(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), size, nullptr, nullptr);
    return utf8;
}
}
