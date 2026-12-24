// Domain: remote-runner
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: what odeum_remote_play reads from a browser and from the TURN service: the SDP
// offer, the credentials reply, the STUN list and RTP headers (remote_play/src sdp.cpp, ice.cpp).
#include "../fuzz_input.hpp"
#include <odeum/remote_play/ice.hpp>
#include <odeum/remote_play/sdp.hpp>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::remote_play;
    const std::string input(odeum_fuzz::text(data, size));
    if (const auto video = pick_h264(input)) {
        odeum_fuzz::require(video->payload_type >= 0 && video->payload_type <= 127 && !video->mid.empty(), "an offered payload type is out of range");
    }
    for (const auto& server : for_peer(parse_turn_response(input))) odeum_fuzz::require(server.urls.size() == 1, "a peer server has one URL");
    odeum_fuzz::require(!stun_servers(input).empty(), "the STUN list is never empty");
    std::string packet = input;
    if (!rewrite_rtp_header(packet, 96, 0x01020304)) odeum_fuzz::require(packet == input, "a refused packet was changed");
    return 0;
}
