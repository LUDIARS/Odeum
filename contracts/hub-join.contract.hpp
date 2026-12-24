// Domain: live-relay
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/protocol/include/odeum/ticket.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace odeum::contracts {
// C-15: service tickets never join a room.
inline const auto hub_join_checks = augur::post_only([](std::uint64_t, const Ticket& ticket, const auto&...) {
    return ticket.role == Role::presenter || ticket.role == Role::viewer || ticket.role == Role::overlay || ticket.role == Role::producer;
});
// The codes a refusal may carry. Augur's C++ runtime does not observe exceptions, so
// native/tests/relay_contract_tests.cpp checks this half.
inline bool hub_join_refusal(const ProtocolError& error) {
    constexpr std::array codes{"presenter_exists", "producer_exists", "slot_unavailable", "capacity", "forbidden", "invite_conflict"};
    return std::find(codes.begin(), codes.end(), error.code) != codes.end();
}
}
