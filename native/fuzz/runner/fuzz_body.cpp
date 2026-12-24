// Domain: remote-runner
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: JSON bodies odeum-runner receives over HTTP: a farm host's report and lease calls,
// the stream settings, the in-app bridge's state and the TURN reply (runner/core).
#include "../fuzz_input.hpp"
#include "core/bridge_contract.hpp"
#include "core/farm.hpp"
#include "core/ice.hpp"
#include "core/json.hpp"
#include "core/stream_prefs.hpp"

namespace {
template<class Parse> void farm_body(Parse parse) {
    try {
        (void)parse();
    } catch (const odeum::runner::FarmError&) {
    }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::runner;
    const auto json = try_parse_json(odeum_fuzz::text(data, size), http_body_limits);
    if (!json) return 0;
    farm_body([&] { return parse_host_report(*json); });
    farm_body([&] { return parse_acquire(*json); });
    farm_body([&] { return parse_release(*json); });
    farm_body([&] { return parse_renew(*json); });
    const auto patch = parse_stream_prefs_patch(*json);
    if (const auto* accepted = std::get_if<StreamPrefsPatch>(&patch)) {
        RuntimeStreamPrefs prefs;
        const auto applied = prefs.apply(*accepted);
        if (applied.max_width) odeum_fuzz::require(*applied.max_width >= 0 && *applied.max_width <= 7680, "maxWidth out of range");
    }
    (void)parse_bridge_state(*json);
    for (const auto& server : flatten_for_peer(parse_turn_response(*json))) odeum_fuzz::require(server.urls.size() == 1, "a peer server has one URL");
    return 0;
}
