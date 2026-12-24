// Domain: remote-runner
// @implements SPEC-odeum-remote-play-lib
// StreamHub over libdatachannel (ODEUM_REMOTE_PLAY_WEBRTC=ON). One ffmpeg per
// target sends H.264 RTP to a loopback port; every packet is rewritten to each
// viewer's payload type / SSRC and sent on its send-only video track.
// libdatachannel calls back on its own threads, so connections are closed by a
// reaper thread, never inside those callbacks (RP-INV-02).
#include "odeum/remote_play/stream_hub.hpp"

#include "capture_process.hpp"
#include "odeum/remote_play/capture.hpp"
#include "odeum/remote_play/sdp.hpp"
#include "rtp_receiver.hpp"

#include <rtc/rtc.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <thread>

namespace odeum::remote_play {
namespace {

constexpr const char* kH264Profile   = "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f";
constexpr auto        kGatheringWait = std::chrono::seconds(5);

std::uint32_t random_ssrc() {
    static std::mutex           m;
    static std::mt19937         rng{std::random_device{}()};
    std::lock_guard<std::mutex> lock(m);
    return std::uniform_int_distribution<std::uint32_t>(1, 0x7ffffffe)(rng);
}

bool ffmpeg_problem(std::string_view line) {
    std::string lower(line);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.find("error") != std::string::npos || lower.find("failed") != std::string::npos ||
           lower.find("could not") != std::string::npos;
}

struct Viewer {
    std::string                          id, target;
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::Track>          track;
    int                                  payload_type = kVideoPayloadType;
    std::uint32_t                        ssrc         = 0;
    std::function<void()>                on_closed;
    std::mutex                           gather_mutex;
    std::condition_variable              gathered;
    bool                                 gathering_done = false;
};

struct Source {
    CaptureTarget                        target;
    RtpReceiver                          receiver;
    std::unique_ptr<CaptureProcess>      ffmpeg;
    std::mutex                           viewers_mutex;
    std::vector<std::shared_ptr<Viewer>> viewers;
};

class RtcStreamHub final : public StreamHub {
public:
    explicit RtcStreamHub(StreamHubConfig config) : config_(std::move(config)) {
        static std::once_flag logger;
        // Diagnostics stay off: SDP and candidates must not reach any log (RP-INV-04).
        std::call_once(logger, [] { rtc::InitLogger(rtc::LogLevel::None); });
        reaper_ = std::thread([this] { reap(); });
    }

    ~RtcStreamHub() override {
        std::vector<std::string> ids;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& [id, v] : viewers_) ids.push_back(id);
        }
        for (const auto& id : ids) close_viewer(id, false);
        {
            std::lock_guard<std::mutex> lock(queue_mutex_);
            quitting_ = true;
        }
        queue_cv_.notify_all();
        if (reaper_.joinable()) reaper_.join();
    }

    bool available() const override { return true; }

    bool open(const std::string& viewer_id, const CaptureTarget& raw_target, const std::string& offer_sdp,
              const std::vector<IceServer>& ice, std::function<void()> on_closed, std::string& answer_sdp,
              std::string& err) override {
        if (offer_sdp.size() > kMaxSdp) {
            err = "sdp_too_large";
            return false;
        }
        const CaptureTarget target = clamped(raw_target);
        const auto          video  = pick_h264(offer_sdp);
        if (!video) {
            err = "no_h264";
            return false;
        }
        if (viewers(target.name) >= kMaxViewersPerTarget) {
            err = "too_many_viewers";
            return false;
        }
        auto viewer          = std::make_shared<Viewer>();
        viewer->id           = viewer_id;
        viewer->target       = target.name;
        viewer->payload_type = video->payload_type;
        viewer->ssrc         = random_ssrc();
        viewer->on_closed    = std::move(on_closed);
        try {
            negotiate(*viewer, *video, offer_sdp, ice);
        } catch (const std::exception& e) {
            if (viewer->pc) viewer->pc->close();
            err = std::string("negotiation failed: ") + e.what();
            return false;
        }
        {
            std::unique_lock<std::mutex> lock(viewer->gather_mutex);
            viewer->gathered.wait_for(lock, kGatheringWait, [&] { return viewer->gathering_done; });
        }
        const auto local = viewer->pc->localDescription();
        if (!local) {
            drop(*viewer);
            err = "no answer (ICE gathering produced nothing)";
            return false;
        }
        answer_sdp = std::string(*local);
        if (!attach(viewer, target, err)) {
            drop(*viewer);
            return false;
        }
        log("info", "remote play: viewer " + viewer_id + " watches " + target.name);
        return true;
    }

    void close(const std::string& viewer_id) override { close_viewer(viewer_id, false); }

    std::size_t viewers(const std::string& target) const override {
        std::lock_guard<std::mutex> lock(mutex_);
        return static_cast<std::size_t>(std::count_if(viewers_.begin(), viewers_.end(),
                                                      [&](const auto& kv) { return kv.second->target == target; }));
    }

private:
    void log(const std::string& level, const std::string& message) const {
        if (config_.log) config_.log(level, message);
    }

    static void drop(Viewer& viewer) {
        try {
            viewer.pc->resetCallbacks();
            viewer.pc->close();
        } catch (const std::exception&) {
            // already closed
        }
    }

    void negotiate(Viewer& viewer, const OfferedVideo& video, const std::string& offer_sdp,
                   const std::vector<IceServer>& ice) {
        rtc::Configuration config;
        for (const auto& server : for_peer(ice)) {
            rtc::IceServer s(server.urls.at(0));
            if (server.username) s.username = *server.username;
            if (server.credential) s.password = *server.credential;
            config.iceServers.push_back(std::move(s));
        }
        config.disableAutoNegotiation = true;
        viewer.pc = std::make_shared<rtc::PeerConnection>(config);

        rtc::Description::Video media(video.mid, rtc::Description::Direction::SendOnly);
        media.addH264Codec(video.payload_type, std::string(kH264Profile));
        if (auto* map = media.rtpMap(video.payload_type)) {
            for (const char* fb : {"nack", "nack pli", "ccm fir"}) map->addFeedback(fb);
        }
        media.addSSRC(viewer.ssrc, std::string("odeum"), std::string("odeum"), std::string("odeum-video"));
        viewer.track = viewer.pc->addTrack(media);

        rtc::Description remote(offer_sdp, rtc::Description::Type::Offer);
        // Every other offered section is rejected instead of answered send-only.
        for (int i = 0; i < remote.mediaCount(); ++i) {
            auto  entry = remote.media(i);
            auto* m     = std::get_if<rtc::Description::Media*>(&entry);
            if (m == nullptr || (*m)->mid() == video.mid) continue;
            auto rejected = (*m)->reciprocate();
            rejected.markRemoved();
            (void)viewer.pc->addTrack(std::move(rejected));
        }

        Viewer* raw = &viewer;
        viewer.pc->onGatheringStateChange([raw](rtc::PeerConnection::GatheringState state) {
            if (state != rtc::PeerConnection::GatheringState::Complete) return;
            {
                std::lock_guard<std::mutex> lock(raw->gather_mutex);
                raw->gathering_done = true;
            }
            raw->gathered.notify_all();
        });
        const std::string id = viewer.id;
        viewer.pc->onStateChange([this, id](rtc::PeerConnection::State state) {
            // Disconnected can recover; the caller closes a viewer whose channel ended.
            if (state == rtc::PeerConnection::State::Failed || state == rtc::PeerConnection::State::Closed) {
                enqueue({id, {}, 0});
            }
        });
        viewer.pc->setRemoteDescription(std::move(remote));
        viewer.pc->setLocalDescription(rtc::Description::Type::Answer);
    }

    /// Joins the target's source, starting ffmpeg for its first viewer (RP-INV-01).
    bool attach(const std::shared_ptr<Viewer>& viewer, const CaptureTarget& target, std::string& err) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = sources_.find(target.name);
        if (it == sources_.end()) {
            auto source    = std::make_shared<Source>();
            source->target = target;
            Source* raw    = source.get();
            if (!source->receiver.start([raw](std::string_view packet) { fan_out(*raw, packet); }, err)) return false;
            const std::string name = target.name;
            source->ffmpeg = CaptureProcess::start(
                config_.ffmpeg, target, source->receiver.port(),
                [this, name](std::string_view line) {
                    if (ffmpeg_problem(line)) log("warn", "remote play: ffmpeg (" + name + "): " + std::string(line.substr(0, 500)));
                },
                [this, name, started = std::weak_ptr<Source>(source)](int code) { enqueue({{}, name, code, started}); }, err);
            if (!source->ffmpeg) {
                err = "window capture could not start (" + err + ")";
                source->receiver.stop();
                return false;
            }
            log("info", "remote play: capturing window \"" + target.window + "\" for " + target.name);
            it = sources_.emplace(target.name, source).first;
        } else if (it->second->target.window != target.window) {
            err = "target name is already streaming a different window";
            return false;
        }
        {
            std::lock_guard<std::mutex> vlock(it->second->viewers_mutex);
            it->second->viewers.push_back(viewer);
        }
        viewers_[viewer->id] = viewer;
        return true;
    }

    static void fan_out(Source& source, std::string_view packet) {
        std::lock_guard<std::mutex> lock(source.viewers_mutex);
        for (const auto& v : source.viewers) {
            if (!v->track || !v->track->isOpen()) continue;
            std::string copy(packet);
            if (!rewrite_rtp_header(copy, v->payload_type, v->ssrc)) continue;
            try {
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): only views the same bytes as another byte type (§C2.5)
                v->track->send(reinterpret_cast<const std::byte*>(copy.data()), copy.size());
            } catch (const std::exception&) {
                // A transport closing under us drops the packet.
            }
        }
    }

    void close_viewer(const std::string& id, bool notify) {
        std::shared_ptr<Viewer> viewer;
        std::shared_ptr<Source> idle;   // left without viewers: stopped outside the lock
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = viewers_.find(id);
            if (it == viewers_.end()) return;
            viewer = it->second;
            viewers_.erase(it);
            if (auto s = sources_.find(viewer->target); s != sources_.end()) {
                bool empty = false;
                {
                    std::lock_guard<std::mutex> vlock(s->second->viewers_mutex);
                    auto& list = s->second->viewers;
                    list.erase(std::remove(list.begin(), list.end(), viewer), list.end());
                    empty = list.empty();
                }
                if (empty) {
                    idle = s->second;
                    sources_.erase(s);
                }
            }
        }
        drop(*viewer);
        if (idle) {
            if (idle->ffmpeg) idle->ffmpeg->terminate();
            idle->receiver.stop();
            idle->ffmpeg.reset();
        }
        if (notify && viewer->on_closed) viewer->on_closed();
    }

    struct Job {
        std::string viewer;   ///< close this viewer, or
        std::string target;   ///< every viewer of this target (its ffmpeg ended)
        int         exit_code = 0;
        std::weak_ptr<Source> started{};
    };

    void enqueue(Job job) {
        {
            std::lock_guard<std::mutex> lock(queue_mutex_);
            queue_.push_back(std::move(job));
        }
        queue_cv_.notify_all();
    }

    void reap() {
        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> lock(queue_mutex_);
                queue_cv_.wait(lock, [this] { return quitting_ || !queue_.empty(); });
                if (quitting_ && queue_.empty()) return;
                job = std::move(queue_.front());
                queue_.pop_front();
            }
            if (!job.viewer.empty()) {
                close_viewer(job.viewer, true);
                continue;
            }
            std::vector<std::string> ids;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                const auto source = sources_.find(job.target);
                if (source == sources_.end() || source->second != job.started.lock()) continue;
                for (const auto& [id, v] : viewers_) {
                    if (v->target == job.target) ids.push_back(id);
                }
            }
            if (!ids.empty()) {
                log("warn", "remote play: capture of " + job.target + " ended (ffmpeg exit " + std::to_string(job.exit_code) +
                                "); is the window open and not minimized?");
            }
            for (const auto& id : ids) close_viewer(id, true);
        }
    }

    StreamHubConfig                                config_;
    mutable std::mutex                             mutex_;
    std::map<std::string, std::shared_ptr<Viewer>> viewers_;
    std::map<std::string, std::shared_ptr<Source>> sources_;
    std::mutex                                     queue_mutex_;
    std::condition_variable                        queue_cv_;
    std::deque<Job>                                queue_;
    bool                                           quitting_ = false;
    std::thread                                    reaper_;
};

} // namespace

std::unique_ptr<StreamHub> make_stream_hub(StreamHubConfig config) {
    return std::make_unique<RtcStreamHub>(std::move(config));
}

} // namespace odeum::remote_play
