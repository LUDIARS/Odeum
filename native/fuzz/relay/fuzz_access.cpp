// Domain: live-relay
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: Host and Origin headers, guest join codes and overlay keys (relay/web_access.cpp,
// invitations.cpp). The input is the Host, a newline, then the Origin; the whole input is the code.
#include "../fuzz_input.hpp"
#include "invitations.hpp"
#include "web_access.hpp"
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::relay;
    static const auto access = WebAccess::from_environment(8790, "ODEUM_FUZZ_UNSET", "ODEUM_FUZZ_UNSET");
    const auto input = odeum_fuzz::text(data, size);
    const auto split = input.find('\n');
    const std::string host(input.substr(0, split));
    const std::string origin(split == std::string_view::npos ? std::string_view() : input.substr(split + 1));
    if (access.allows_same_origin(host, origin)) odeum_fuzz::require(access.allows_host(host), "a refused Host passed the same-origin check");
    (void)access.allows_origin(origin);
    if (const auto code = normalize_join_code(input)) {
        odeum_fuzz::require(code->size() == 10 && normalize_join_code(*code) == code, "a join code is not stable once normalised");
    }
    Invitations invitations;
    for (const bool overlay : {false, true}) {
        try {
            (void)(overlay ? invitations.resolve_overlay(input, 0) : invitations.resolve_join(input, 0));
            odeum_fuzz::require(false, "an unknown invitation was accepted");
        } catch (const odeum::ProtocolError&) {
        }
    }
    return 0;
}
