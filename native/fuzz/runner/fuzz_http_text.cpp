// Domain: remote-runner
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: the text of an HTTP request odeum-runner reads by itself (runner/app
// http_types.cpp, runner/core web_access.cpp) and the URLs it is configured with (http_client.cpp).
#include "../fuzz_input.hpp"
#include "adapters/http_client.hpp"
#include "app/http_types.hpp"
#include "core/ice.hpp"
#include "core/web_access.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::runner;
    const auto input = odeum_fuzz::text(data, size);
    (void)parse_query(input);
    (void)path_segments(input);
    // Whatever is encoded for a URL must read back as the same text.
    const auto clean = sanitize_utf8(input);
    odeum_fuzz::require(percent_decode(encode_uri_component(clean), false) == clean, "percent encoding does not round-trip");

    if (const auto url = parse_url(input)) {
        const auto again = parse_url(url->origin() + url->target);
        odeum_fuzz::require(again && again->host == url->host && again->port == url->port && again->target == url->target && again->tls == url->tls,
            "a parsed URL does not read back as itself");
    }
    WebAccessPolicy policy;
    policy.enforce_host = true;
    policy.bind_host = "runner.example";
    policy.extra_hosts = {".example.test"};
    policy.extra_origins = {"https://play.example"};
    const auto split = input.find('\n');
    const auto host = input.substr(0, split);
    const auto origin = split == std::string_view::npos ? std::string_view() : input.substr(split + 1);
    if (host_allowed(policy, host)) odeum_fuzz::require(authority_host(host).has_value(), "a malformed Host was allowed");
    (void)origin_allowed(policy, origin, host);
    return 0;
}
