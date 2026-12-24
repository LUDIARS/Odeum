// Domain: live-relay
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/relay/authentication.hpp"
#include <cstdint>
#include <string_view>

namespace odeum::contracts {
// C-6: only service tickets get through.
inline const auto service_checks = augur::post_only([](const Ticket& result, const relay::Authentication&, std::string_view, std::int64_t) {
    return result.role == Role::service;
});
}
