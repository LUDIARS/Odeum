// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/program/core/rtmp_handshake.hpp"
#include <cstdint>

namespace odeum::contracts {
// C-23: only chunk streams with a one-byte header are written.
inline const auto program_chunk_checks = augur::post_only([](std::uint8_t chunk_stream, const auto&...) {
    return chunk_stream >= 2 && chunk_stream <= 63;
});
// The code a refusal may carry. Augur's C++ runtime does not observe exceptions, so
// native/tests/program_contract_tests.cpp checks this half.
inline bool program_chunk_refusal(const program::RtmpError& error) { return error.code == "invalid_chunk"; }
}
