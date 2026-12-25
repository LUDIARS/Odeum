// Domain: test-support
#pragma once
// What every fuzz entry needs: the input as text or bytes, and a check that counts as a failure
// under libFuzzer and in the seed replay alike (assert() is off in Release builds).
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

namespace odeum_fuzz {
inline std::string_view text(const std::uint8_t* data, std::size_t size) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): only views the same bytes as another byte type (§C2.5)
    return {reinterpret_cast<const char*>(data), size};
}
inline std::span<const std::byte> bytes(const std::uint8_t* data, std::size_t size) {
    return std::as_bytes(std::span(data, size));
}
inline void require(bool condition, const char* what) {
    if (condition) return;
    std::cerr << "fuzz: " << what << '\n';
    std::abort();
}
// Calls `use` with each part of the input between separator bytes, the empty ones included.
template<class Use> void for_each_part(std::string_view input, char separator, Use use) {
    while (true) {
        const auto end = input.find(separator);
        use(input.substr(0, end));
        if (end == std::string_view::npos) return;
        input.remove_prefix(end + 1);
    }
}
}
