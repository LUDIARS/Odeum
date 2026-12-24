// Domain: live-relay
#pragma once
#include "augur/contract_runtime.hpp"
#include <cstdint>
#include <string>

namespace odeum::contracts {
// C-16: whoever leaves names the session.
inline const auto hub_leave_checks = augur::post_only([](std::uint64_t, const std::string& sid) { return !sid.empty(); });
}
