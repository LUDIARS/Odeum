// Domain: remote-runner
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: the operator's files odeum-runner reads at start (runner/core app_config.cpp and
// farm.cpp): apps.json, the farm configuration and the saved farm state.
#include "../fuzz_input.hpp"
#include "core/app_config.hpp"
#include "core/bridge_contract.hpp"
#include "core/farm.hpp"
#include "core/json.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::runner;
    const auto input = odeum_fuzz::text(data, size);
    if (const auto port = parse_bridge_port_file(input)) odeum_fuzz::require(*port > 0 && *port < 65536, "bridge port out of range");
    const auto json = try_parse_json(input, config_file_limits);
    if (!json) return 0;
    try {
        const auto config = parse_apps_config(*json);
        for (const auto& app : config.apps) {
            (void)to_json(app);
            (void)resolve_bridge_target(config.apps, app.id);
        }
    } catch (const ConfigError&) {
    }
    try {
        (void)parse_farm_config(*json);
    } catch (const FarmContractError&) {
    }
    try {
        const auto state = parse_farm_state(*json);
        const auto saved = to_json(state);
        odeum_fuzz::require(to_json(parse_farm_state(saved)) == saved, "a saved farm state does not read back as itself");
        for (auto [id, device] : state.devices) {
            reconcile_device(device, 1'800'000'000'000, 60'000);
            (void)device_availability(device);
        }
    } catch (const FarmContractError&) {
    }
    return 0;
}
