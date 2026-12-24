// Domain: program-production
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: an encoder's Annex-B access unit turned into FLV tags (program/core flv.cpp), the
// bytes both the recording and YouTube receive.
#include "../fuzz_input.hpp"
#include "core/flv.hpp"
#include <stdexcept>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::program;
    const auto input = odeum_fuzz::bytes(data, size);
    try {
        if (const auto sets = find_parameter_sets(input)) (void)flv_serialize(avc_sequence_header(*sets));
    } catch (const std::invalid_argument&) {
        // An SPS under 4 bytes or parameter sets over 64 KiB.
    }
    const auto video = avc_frame(input, true, 0xfffffffe, -40);
    odeum_fuzz::require(flv_serialize(video).size() == video.body.size() + 15, "an FLV tag has the wrong size");
    const auto audio = aac_frame(input, 0);
    odeum_fuzz::require(audio.body.size() == input.size() + 2, "an AAC tag has the wrong size");
    return 0;
}
