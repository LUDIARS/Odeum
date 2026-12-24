// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/program/core/publish_supervisor.hpp"

namespace odeum::contracts {
// C-25: no retry after a stop, otherwise the next one comes in 1 to 30 seconds.
inline const auto program_reconnect_checks = augur::post_only([](program::Millis delay_ms, program::Millis) {
    return delay_ms == 0 || (delay_ms >= 1000 && delay_ms <= 30000);
});
}
