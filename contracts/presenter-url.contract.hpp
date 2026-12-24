// Domain: live-presenter
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/presenter/core/launch_url.hpp"
#include <algorithm>
#include <string_view>

namespace odeum::contracts {
// C-7: a wss relay and a ticket of three nonempty parts.
inline const auto presenter_url_checks = augur::post_only([](const presenter::LaunchRequest& result, std::string_view, std::string_view) {
    const std::string_view ticket = result.ticket;
    const auto first = ticket.find('.');
    const auto last = ticket.rfind('.');
    return result.relay.starts_with("wss://") && std::count(ticket.begin(), ticket.end(), '.') == 2 &&
        first > 0 && last > first + 1 && last + 1 < ticket.size();
});
}
