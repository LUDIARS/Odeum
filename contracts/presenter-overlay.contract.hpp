// Domain: live-presenter
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/presenter/core/overlay_state.hpp"
#include <algorithm>
#include <cstdint>

namespace odeum::contracts {
// C-9, what one call shows: a burst never takes good away, so the total never goes below zero.
inline const auto presenter_overlay_checks = augur::post_only([](bool, const Message& message, presenter::Millis) {
    return message.type != MessageType::reaction_burst || message.body.at("good").get<std::int64_t>() >= 0;
});
// C-9, the state itself once expire(now) ran. Augur hands predicates the result and the arguments
// but not the object, so native/tests/presenter_contract_tests.cpp checks this half.
inline bool presenter_overlay_holds(const presenter::OverlayState& state, presenter::Millis now) {
    return state.good_total() >= 0 && state.comments().size() <= state.limits().comment_limit &&
        std::all_of(state.stamps().begin(), state.stamps().end(), [now](const auto& stamp) { return stamp.expires_at > now; });
}
}
