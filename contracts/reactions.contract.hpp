// Domain: live-relay
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/relay/reactions.hpp"
#include <string>

namespace odeum::contracts {
// C-3: one message adds at most a second's worth of good (30).
inline const auto reactions_checks = augur::post_only([](const relay::ReactionResult& result, const std::string&, const Message&, relay::Millis) {
    return result.accepted >= 0 && result.accepted <= 30;
});
}
