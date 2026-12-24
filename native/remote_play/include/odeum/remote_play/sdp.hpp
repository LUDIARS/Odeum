// Domain: remote-runner
#pragma once
// Which payload type of a browser's offer carries our H.264, and our own RTP header rewrite.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace odeum::remote_play {

constexpr std::size_t kMaxSdp = 32 * 1024;

struct OfferedVideo {
    std::string mid;
    int         payload_type = 0;
};

/// The first m=video section decides: H.264/90000 with packetization-mode=1,
/// preferring 42e01f, then 42e0 / 42c0, then 4200. nullopt when it has none.
std::optional<OfferedVideo> pick_h264(const std::string& offer_sdp);

/// RTP from one capture goes to every viewer with that viewer's payload type and SSRC.
/// False (unchanged) when `packet` is not RTP v2 of at least 12 bytes; the marker bit stays.
bool rewrite_rtp_header(std::string& packet, int payload_type, std::uint32_t ssrc);

} // namespace odeum::remote_play
