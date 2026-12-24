// Domain: live-relay
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/relay/reactions.hpp"
#include <cstdint>
#include <optional>

namespace odeum::contracts {
// C-5: a burst that is sent carries at least one reaction.
inline const auto burst_checks = augur::post_only([](const std::optional<Json>& result, relay::Millis) {
    if (!result) return true;
    auto total = result->at("good").get<std::int64_t>();
    for (const auto& [kind, count] : result->at("stamps").items()) total += count.get<std::int64_t>();
    return total > 0;
});
}
