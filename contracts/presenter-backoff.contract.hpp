// Domain: live-presenter
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/presenter/core/reconnect_backoff.hpp"

namespace odeum::contracts {
// C-8: the delay stays between half a second and half a minute.
inline const auto presenter_backoff_checks = augur::post_only([](presenter::Millis delay_ms) {
    return delay_ms >= 500 && delay_ms <= 30000;
});
}
