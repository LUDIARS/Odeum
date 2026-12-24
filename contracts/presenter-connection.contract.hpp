// Domain: live-presenter
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/presenter/core/connection_monitor.hpp"
#include <cstdint>

namespace odeum::contracts {
// C-12: an expired ticket stops the retries; otherwise the next one comes in half a second to half a
// minute. A link that was already stopped has nothing to retry.
inline const auto presenter_connection_checks = augur::post_only([](const presenter::RetryDecision& decision, std::int64_t, presenter::Millis) {
    if (decision.ticket_expired) return !decision.retry;
    if (!decision.retry) return decision.delay_ms == 0;
    return decision.delay_ms >= 500 && decision.delay_ms <= 30000;
});
}
