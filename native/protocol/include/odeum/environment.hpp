// Domain: live-protocol
#pragma once
#include <cstdlib>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

namespace odeum {
// Startup configuration owns its copy: never retain a CRT environment pointer. A missing
// variable is distinct from an explicitly empty value; callers decide whether empty is valid.
inline std::optional<std::string> environment_value(const char* name) {
#ifdef _MSC_VER
    char* raw = nullptr;
    std::size_t size = 0;
    const auto error = _dupenv_s(&raw, &size, name);
    const std::unique_ptr<char, decltype(&std::free)> value(raw, &std::free);
    if (error != 0) throw std::runtime_error("Cannot read environment configuration");
    if (!value) return std::nullopt;
    return std::string(value.get());
#else
    const auto value = std::getenv(name);
    if (!value) return std::nullopt;
    return std::string(value);
#endif
}
}
