// Domain: live-relay
#pragma once
#include "augur/contract_runtime.hpp"
#include <cstdint>

namespace odeum::contracts {
// C-17: participants are numbered from 1.
inline const auto media_refresh_checks = augur::post_only([](std::uint64_t id) { return id > 0; });
}
