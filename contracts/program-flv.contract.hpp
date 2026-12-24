// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/program/core/flv.hpp"
#include <cstddef>

namespace odeum::contracts {
// C-20: an AVC sequence header (version 1, 4-byte NAL lengths, one SPS) with the SPS's profile.
inline const auto program_flv_checks = augur::post_only([](const program::FlvTag& tag, const program::AvcParameterSets& sets) {
    const auto& body = tag.body;
    return body.size() > 10 && sets.sps.size() > 1 && body[0] == std::byte{0x17} && body[1] == std::byte{0} && body[5] == std::byte{1} &&
        body[9] == std::byte{0xff} && body[10] == std::byte{0xe1} && body[6] == sets.sps[1];
});
}
