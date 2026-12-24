// Domain: live-relay
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/protocol/include/odeum/slot.hpp"
#include <cstddef>
#include <string_view>

namespace odeum::contracts {
// C-13: only program and input1..input<max_inputs> are let through.
inline const auto slot_checks = augur::post_only([](std::string_view slot, std::size_t max_inputs) {
    const auto index = input_index(slot);
    return slot == program_slot || (index && *index <= max_inputs);
});
}
