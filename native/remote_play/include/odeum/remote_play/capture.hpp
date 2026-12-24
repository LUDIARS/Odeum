// Domain: remote-runner
#pragma once
// The ffmpeg command line that encodes window frames from stdin as H.264 RTP.
#include "odeum/remote_play/target.hpp"

#include <string>
#include <vector>

namespace odeum::remote_play {

constexpr int kVideoPayloadType = 96;
constexpr int kRtpPacketSize    = 1200;

/// Length-delimited BGRA bitmap frames from Windows Graphics Capture -> even sides -> libx264 (baseline, zerolatency,
/// no B frames, a key frame every second) -> rtp://127.0.0.1:<rtp_port>.
std::vector<std::string> capture_args(const CaptureTarget& target, int rtp_port);

} // namespace odeum::remote_play
