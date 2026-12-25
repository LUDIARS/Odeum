// Domain: remote-runner
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: RTCP feedback from a browser and the RTP header rewrite (runner/core rtcp.cpp).
#include "../fuzz_input.hpp"
#include "core/rtcp.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::runner;
    const auto input = odeum_fuzz::text(data, size);
    (void)parse_rtcp_feedback(input);
    std::string packet(input);
    if (!rewrite_rtp_header(packet, 111, 0xfffffffe)) odeum_fuzz::require(packet == input, "a refused packet was changed");
    odeum_fuzz::require(packet.size() == input.size(), "the rewrite changed the packet's size");
    return 0;
}
