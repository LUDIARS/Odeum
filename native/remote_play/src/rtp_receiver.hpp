// Domain: remote-runner
#pragma once
/// A loopback UDP socket on a free port that hands every datagram to a
/// callback on its own thread (ffmpeg's RTP output). Datagrams that fill the
/// 2 KiB buffer are dropped (ffmpeg sends at most 1200 bytes).
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <thread>

namespace odeum::remote_play {

// Thread-safety: thread-compatible: one owner calls start() and stop(). The packet callback runs on the
// receiver's thread and must not call stop(), which joins that thread.
class RtpReceiver {
public:
    using PacketFn = std::function<void(std::string_view packet)>;
    RtpReceiver() = default;
    ~RtpReceiver();
    RtpReceiver(const RtpReceiver&)            = delete;
    RtpReceiver& operator=(const RtpReceiver&) = delete;

    /// Bind 127.0.0.1:0 and start reading. False with `err`.
    bool start(PacketFn on_packet, std::string& err);
    void stop();
    int  port() const { return port_; }

private:
    void loop();

    std::intptr_t     socket_ = -1;
    int               port_   = 0;
    PacketFn          on_packet_;
    std::atomic<bool> running_{false};
    std::thread       thread_;
};

} // namespace odeum::remote_play
