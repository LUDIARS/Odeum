// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace odeum::contracts {
// C-24: nothing, or a 32-bit sequence number. The compiler decides it: another result type does not build.
inline const auto program_ack_checks = augur::post_only([](const std::same_as<std::optional<std::uint32_t>> auto&, std::size_t) {
    return true;
});
}
