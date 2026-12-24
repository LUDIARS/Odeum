// Domain: live-relay
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: an SDP offer or answer and an ICE candidate from a participant (relay/media_sdp.cpp
// over libdatachannel's parser), in the order MediaRoom::signal and publish use them.
#include "../fuzz_input.hpp"
#include "media_sdp.hpp"
#include <set>
#include <stdexcept>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::relay;
    if (size > odeum::max_message_bytes) return 0; // the wire message that carries it is no longer
    const std::string input(odeum_fuzz::text(data, size));
    // Every refusal is an exception the connection answers with an error; a crash is the failure.
    try {
        const rtc::Description offer(input, "offer");
        validate_offer(offer);
        auto description = offer;
        for (int i = 0; i < description.mediaCount(); ++i) {
            auto media = *std::get<rtc::Description::Media*>(description.media(i));
            for (const auto pt : media.payloadTypes()) if (!supported_codec(media, pt)) media.removeRtpMap(pt);
            odeum_fuzz::require(!media.payloadTypes().empty(), "a validated section has no codec left");
            const auto copy = downstream_media(media, "slot-1");
            odeum_fuzz::require(copy.mid() == "slot-1" && copy.getSSRCs().size() == 1, "a downstream section lost its mid or SSRC");
        }
    } catch (const std::exception&) {
    }
    try {
        const rtc::Description answer(input, "answer");
        const std::set<std::string> mids{"0", "1", "slot-1", "video", "audio"};
        validate_answer(answer, mids, mids, 2);
    } catch (const std::exception&) {
    }
    try {
        const rtc::Candidate candidate(input, "0");
        (void)public_candidate(std::string(candidate), "203.0.113.7");
    } catch (const std::exception&) {
    }
    (void)public_candidate(input, "203.0.113.7");
    return 0;
}
