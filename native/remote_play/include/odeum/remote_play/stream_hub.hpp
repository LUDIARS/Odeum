// Domain: remote-runner
#pragma once
// One ffmpeg capture per target, fanned out to every viewer's WebRTC peer
// connection (send-only H.264). Without ODEUM_REMOTE_PLAY_WEBRTC every open()
// answers "webrtc_unavailable".
#include "odeum/remote_play/ice.hpp"
#include "odeum/remote_play/target.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace odeum::remote_play {

constexpr std::size_t kMaxViewersPerTarget = 4;

using LogFn = std::function<void(const std::string& level, const std::string& message)>;

struct StreamHubConfig {
    std::string ffmpeg = "ffmpeg";   ///< a path, or a name looked up on PATH
    LogFn       log;                 ///< never given SDP, candidates or secrets
};

class StreamHub {
public:
    virtual ~StreamHub() = default;
    virtual bool available() const = 0;
    /// Answer `offer_sdp` for `target` (waits up to 5 s for ICE gathering).
    /// `on_closed` runs once if the viewer ends by itself (its peer failed or
    /// the capture ended), never after close(). False with `err`:
    /// "webrtc_unavailable", "no_h264", "too_many_viewers", "sdp_too_large",
    /// or why negotiation / ffmpeg failed.
    virtual bool open(const std::string& viewer, const CaptureTarget& target, const std::string& offer_sdp,
                      const std::vector<IceServer>& ice, std::function<void()> on_closed, std::string& answer_sdp,
                      std::string& err) = 0;
    virtual void        close(const std::string& viewer) = 0;
    virtual std::size_t viewers(const std::string& target) const = 0;
};

std::unique_ptr<StreamHub> make_stream_hub(StreamHubConfig config);

} // namespace odeum::remote_play
