// Domain: live-protocol
// @implements SPEC-ODEUM-RELAY-STRUCTURE
#pragma once
// The liveness answer every Odeum HTTP service gives on /api/health (AIFormat RULE_SRE §2). It has no
// authentication, so it says nothing else.
#include <odeum/environment.hpp>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace odeum {
// The version this process was started as: Excubitor puts it in the environment. Read once, so the
// answer stays that of the running process and never becomes a constant in the source.
inline const std::string& service_version() {
    static const std::string version = [] {
        auto value = environment_value("EXCUBITOR_SERVICE_VERSION");
        return value && !value->empty() ? *value : std::string("unknown");
    }();
    return version;
}
// `code` is the service's code in excubitor.catalog.yaml.
inline nlohmann::json service_health(std::string_view code) {
    return {{"ok", true}, {"service", code}, {"version", service_version()}};
}
}
