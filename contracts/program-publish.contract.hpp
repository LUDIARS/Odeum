// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/program/core/rtmp_handshake.hpp"
#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <span>
#include <vector>

namespace odeum::contracts {
// C-22: the answer is the bytes to send back. The compiler decides it: another result type does not build.
inline const auto program_publish_checks = augur::post_only([](const std::same_as<std::vector<std::byte>> auto&, std::span<const std::byte>) {
    return true;
});
// The codes a refusal may carry. Augur's C++ runtime does not observe exceptions, so
// native/tests/program_contract_tests.cpp checks this half.
inline bool program_publish_refusal(const program::RtmpError& error) {
    constexpr std::array codes{"connect_rejected", "publish_rejected", "unsupported_version", "invalid_chunk", "timeout"};
    return std::find(codes.begin(), codes.end(), error.code) != codes.end();
}
}
