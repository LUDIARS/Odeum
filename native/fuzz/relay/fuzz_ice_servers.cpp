// Domain: live-relay
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: the ICE server list from the relay's configuration (relay/ice_directory.cpp over
// libdatachannel's URL parser).
#include "../fuzz_input.hpp"
#include "ice_directory.hpp"
#include <odeum/json_limits.hpp>
#include <stdexcept>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    try {
        const auto set = odeum::relay::parse_ice_servers(odeum::parse_json_within(odeum_fuzz::text(data, size), odeum::config_limits));
        odeum_fuzz::require(set.servers.size() <= 16 * 16, "more ICE servers than the limits allow");
    } catch (const std::exception&) {
        // Refusals are std::runtime_error, ProtocolError, a JSON error or libdatachannel's
        // std::invalid_argument; the relay stops at start-up with any of them.
    }
    return 0;
}
