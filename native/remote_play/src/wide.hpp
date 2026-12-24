// Domain: remote-runner
// @implements SPEC-odeum-remote-play-lib
#pragma once
// Windows only: UTF-8 -> UTF-16 for the W APIs.
#include <windows.h>

#include <string>

namespace odeum::remote_play {

inline std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

} // namespace odeum::remote_play
