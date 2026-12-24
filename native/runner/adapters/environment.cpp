// Domain: remote-runner
#include "environment.hpp"
#ifdef _WIN32
#include "utf16_windows.hpp"
#include <windows.h>
#include <shellapi.h>
#include <stdexcept>
#else
#include <cstdlib>
#endif

namespace odeum::runner {
#ifdef _WIN32
std::optional<std::string> environment_utf8(const char* name) {
    const std::string ascii(name);
    const std::wstring wide(ascii.begin(), ascii.end());  // names are ASCII literals
    std::wstring value(256, L'\0');
    for (;;) {
        SetLastError(ERROR_SUCCESS);
        const DWORD n = GetEnvironmentVariableW(wide.c_str(), value.data(), static_cast<DWORD>(value.size()));
        if (n == 0) {
            if (GetLastError() == ERROR_SUCCESS) return std::string();
            return std::nullopt;
        }
        if (n < value.size()) return narrow_utf16({value.data(), n});
        value.resize(n);  // too small: n includes the terminator
    }
}

std::vector<std::string> arguments_utf8(int, char**) {
    int count = 0;
    auto** wide = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!wide) throw std::runtime_error("Cannot read the command line");
    std::vector<std::string> out;
    for (int i = 1; i < count; ++i) out.push_back(narrow_utf16(wide[i]));
    LocalFree(wide);
    return out;
}

Utf8Console::Utf8Console() : previous_(GetConsoleOutputCP()) { SetConsoleOutputCP(CP_UTF8); }
Utf8Console::~Utf8Console() { if (previous_ != 0) SetConsoleOutputCP(previous_); }
#else
std::optional<std::string> environment_utf8(const char* name) {
    const char* value = std::getenv(name);
    if (!value) return std::nullopt;
    return std::string(value);
}

std::vector<std::string> arguments_utf8(int argc, char** argv) {
    return argc > 1 ? std::vector<std::string>(argv + 1, argv + argc) : std::vector<std::string>();
}

Utf8Console::Utf8Console() = default;
Utf8Console::~Utf8Console() = default;
#endif
}
