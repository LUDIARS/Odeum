// Domain: remote-runner
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: the in-app bridge's framed H.264 stream and its response headers, cut into RTP
// packets (runner/core h264.cpp, bridge_contract.cpp). The first input byte sets the chunk size.
#include "../fuzz_input.hpp"
#include "core/bridge_contract.hpp"
#include "core/h264.hpp"
#include <algorithm>
#include <map>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::runner;
    if (size == 0) return 0;
    const std::size_t step = std::size_t{data[0]} + 1;
    const auto input = odeum_fuzz::text(data + 1, size - 1);
    BridgeH264FrameReader reader;
    H264RtpPacketizer packetizer(96, rtp_mtu, 65530, 0x01020304);
    try {
        for (std::size_t at = 0; at < input.size(); at += step) {
            for (const auto& frame : reader.push(input.substr(at, step))) {
                for (const auto& packet : packetizer.packetize(frame.data, frame.timestamp_us)) {
                    odeum_fuzz::require(packet.size() > 12 && packet.size() <= rtp_mtu, "an RTP packet does not fit the MTU");
                }
            }
        }
    } catch (const FrameTooLarge&) {
    }
    std::map<std::string, std::string> headers;
    static constexpr const char* names[] = {"x-frame-width", "x-frame-height", "x-frame-fps", "x-frame-pixfmt"};
    std::size_t next = 0;
    odeum_fuzz::for_each_part(input, '\n', [&](std::string_view value) {
        if (next < std::size(names)) headers.emplace(names[next++], std::string(value));
    });
    if (const auto meta = parse_frame_headers(headers, 30)) {
        odeum_fuzz::require(meta->width > 0 && meta->width <= 7680 && meta->height > 0 && meta->height <= 4320 && meta->fps > 0 && meta->fps <= 240,
            "frame headers out of range");
    }
    return 0;
}
