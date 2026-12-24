// Domain: live-relay
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/relay/poll.hpp"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace odeum::contracts {
// C-4: a tally of 2 to 6 choices, none counted more often than people answered.
inline const auto poll_checks = augur::post_only([](const Json& result, const std::string&, const std::string&, const std::vector<int>&) {
    const auto answered = result.at("answered").get<std::int64_t>();
    const auto counts = result.at("counts").get<std::vector<std::int64_t>>();
    return answered >= 0 && counts.size() >= 2 && counts.size() <= 6 &&
        std::all_of(counts.begin(), counts.end(), [answered](std::int64_t n) { return n >= 0 && n <= answered; });
});
}
