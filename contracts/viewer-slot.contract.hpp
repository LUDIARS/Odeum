// Domain: live-relay
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/protocol/include/odeum/slot.hpp"
#include <cstddef>
#include <optional>
#include <set>
#include <string>

namespace odeum::contracts {
// C-14: program when it is live, otherwise the lowest-numbered live input, otherwise nothing.
inline const auto viewer_slot_checks = augur::post_only([](const std::optional<std::string>& result, const std::set<std::string>& live) {
    if (live.contains(std::string(program_slot))) return result == program_slot;
    for (std::size_t index = 1; index <= max_input_slots; ++index)
        if (live.contains(input_slot(index))) return result == input_slot(index);
    return !result.has_value();
});
}
