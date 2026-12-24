// Domain: remote-runner
// @implements SPEC-odeum-remote-play-lib
// A build without WebRTC (ODEUM_REMOTE_PLAY_WEBRTC=OFF): nothing streams.
#include "odeum/remote_play/stream_hub.hpp"

namespace odeum::remote_play {
namespace {

class UnavailableStreamHub final : public StreamHub {
public:
    bool available() const override { return false; }
    bool open(const std::string&, const CaptureTarget&, const std::string&, const std::vector<IceServer>&,
              std::function<void()>, std::string&, std::string& err) override {
        err = "webrtc_unavailable";
        return false;
    }
    void        close(const std::string&) override {}
    std::size_t viewers(const std::string&) const override { return 0; }
};

} // namespace

std::unique_ptr<StreamHub> make_stream_hub(StreamHubConfig) { return std::make_unique<UnavailableStreamHub>(); }

} // namespace odeum::remote_play
