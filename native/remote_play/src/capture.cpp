// Domain: remote-runner
#include "odeum/remote_play/capture.hpp"

#include <algorithm>

namespace odeum::remote_play {

CaptureTarget clamped(CaptureTarget target) {
    target.fps     = std::clamp(target.fps, kMinFps, kMaxFps);
    target.bitrate = std::clamp(target.bitrate, kMinBitrate, kMaxBitrate);
    return target;
}

std::vector<std::string> capture_args(const CaptureTarget& raw, int rtp_port) {
    const CaptureTarget target = clamped(raw);
    const std::string   fps    = std::to_string(target.fps);
    const std::string   kbps   = std::to_string(target.bitrate / 1000) + "k";
    return {
        "-hide_banner", "-loglevel", "warning",
        "-f", "image2pipe", "-c:v", "bmp", "-framerate", fps, "-probesize", "32", "-analyzeduration", "0", "-i", "pipe:0",
        "-an",
        // yuv420p needs even sides; a window can be any size.
        "-vf", "crop=trunc(iw/2)*2:trunc(ih/2)*2",
        "-c:v", "libx264", "-preset", "veryfast", "-tune", "zerolatency",
        "-profile:v", "baseline", "-level", "3.1", "-pix_fmt", "yuv420p",
        "-b:v", kbps, "-maxrate", kbps, "-bufsize", kbps, "-bf", "0", "-g", fps,
        "-payload_type", std::to_string(kVideoPayloadType),
        "-f", "rtp", "rtp://127.0.0.1:" + std::to_string(rtp_port) + "?pkt_size=" + std::to_string(kRtpPacketSize),
    };
}

} // namespace odeum::remote_play
