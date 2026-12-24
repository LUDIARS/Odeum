// Domain: live-protocol
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/protocol/include/odeum/ticket.hpp"
#include <cstdint>
#include <string_view>

namespace odeum::contracts {
// C-2: a verified ticket names its holder, has a role tickets may carry (overlay is relay-internal)
// and expires within five minutes.
inline const auto ticket_checks = augur::post_only([](const Ticket& result, std::string_view, std::int64_t now) {
    const bool role = result.role == Role::presenter || result.role == Role::viewer || result.role == Role::service ||
        result.role == Role::producer;
    return !result.sub.empty() && role && result.exp > now && result.exp <= now + 300;
});
}
