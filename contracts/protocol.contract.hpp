// Domain: live-protocol
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/protocol/include/odeum/message.hpp"
#include <string_view>

namespace odeum::contracts {
// C-1: the result is one of the wire's message types.
inline const auto protocol_checks = augur::post_only([](const Message& result, std::string_view) {
    return result.type >= MessageType::welcome && result.type <= MessageType::track_closed;
});
}
