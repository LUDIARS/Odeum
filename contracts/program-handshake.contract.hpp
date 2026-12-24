// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/program/core/rtmp_handshake.hpp"
#include <cstddef>

namespace odeum::contracts {
// C-21: the handshake never takes more than S0 + S1 + S2.
inline const auto program_handshake_checks = augur::post_only([](std::size_t consumed, const auto&...) {
    return consumed <= 1 + 2 * program::rtmp_handshake_size;
});
// The code a refusal may carry. Augur's C++ runtime does not observe exceptions, so
// native/tests/program_contract_tests.cpp checks this half.
inline bool program_handshake_refusal(const program::RtmpError& error) { return error.code == "unsupported_version"; }
}
