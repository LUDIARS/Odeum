// Domain: live-presenter
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/presenter/core/poll_draft.hpp"
#include <algorithm>
#include <string>

namespace odeum::contracts {
// C-10: a poll.open message with a question and 2 to 6 choices of 1 to 60 characters.
inline const auto presenter_poll_checks = augur::post_only([](const Json& result, const std::string&) {
    const auto& choices = result.at("choices");
    return result.at("type") == "poll.open" && !result.at("question").get_ref<const std::string&>().empty() &&
        choices.size() >= 2 && choices.size() <= 6 && result.at("multi").is_boolean() &&
        std::all_of(choices.begin(), choices.end(), [](const Json& choice) {
            const auto length = utf8_length(choice.get_ref<const std::string&>());
            return length > 0 && length <= 60;
        });
});
}
