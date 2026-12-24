// Domain: live-presenter
#include "contract_check.hpp"
#include "core/connection_monitor.hpp"
#include "core/launch_url.hpp"
#include "core/video_pipeline.hpp"
#include "../../contracts/presenter-backoff.contract.hpp"
#include "../../contracts/presenter-connection.contract.hpp"
#include "../../contracts/presenter-keyframe.contract.hpp"
#include "../../contracts/presenter-overlay.contract.hpp"
#include "../../contracts/presenter-poll.contract.hpp"
#include "../../contracts/presenter-url.contract.hpp"
using namespace odeum;
using namespace odeum::presenter;
using namespace odeum::contracts;

// Each contract is held against what the presenter really returns, then against a broken result.
namespace {
void link() {
    // C-7
    const std::string_view text = "odeum://present?relay=wss%3A%2F%2Frelay.example&ticket=YQ.Yg.Yw";
    check(holds(presenter_url_checks, parse_launch_url(text), text, "present"), "C-7 holds");
    for (const auto& [relay, ticket] : {std::pair{"ws://relay.example", "a.b.c"}, {"wss://r", "a.b"}, {"wss://r", "a.b.c.d"},
             {"wss://r", ".b.c"}, {"wss://r", "a..c"}, {"wss://r", "a.b."}, {"wss://r", ""}})
        check(!holds(presenter_url_checks, LaunchRequest{relay, ticket, {}}, text, "present"), "C-7 broken");
}

void reconnecting() {
    // C-8, up to the ceiling
    ReconnectBackoff backoff;
    for (int i = 0; i < 10; ++i) check(holds(presenter_backoff_checks, backoff.next()), "C-8 holds");
    for (const Millis delay : {499, 30001}) check(!holds(presenter_backoff_checks, delay), "C-8 broken");
    // C-12: a retry, the expiry, then a link that was stopped
    ConnectionMonitor monitor;
    monitor.start(1000);
    const auto retry = monitor.closed(900, 0), expired = monitor.closed(1000, 100000);
    monitor.stop();
    const auto stopped = monitor.closed(1000, 100000);
    check(retry.retry && expired.ticket_expired && !stopped.retry && !stopped.ticket_expired, "All three decisions");
    for (const auto& decision : {retry, expired, stopped}) check(holds(presenter_connection_checks, decision, std::int64_t{0}, Millis{0}), "C-12 holds");
    for (const auto& decision : {RetryDecision{true, true, 500}, {false, false, 500}, {true, false, 499}, {true, false, 30001}})
        check(!holds(presenter_connection_checks, decision, std::int64_t{0}, Millis{0}), "C-12 broken");
}

void overlay() {
    // C-9
    OverlayLimits limits;
    limits.comment_limit = 2;
    OverlayState state(limits);
    const auto from = R"("from":{"sub":"u","name":"N"},"at":1})";
    const auto apply = [&](const std::string& wire, Millis now) {
        const auto message = parse_message(wire);
        const bool applied = state.apply(message, now);
        state.expire(now);
        return holds(presenter_overlay_checks, applied, message, now) && presenter_overlay_holds(state, now);
    };
    for (Millis now = 0; now < 5000; now += 1000) {
        check(apply(R"({"type":"reaction.burst","good":30,"stamps":{"clap":2}})", now), "C-9 holds for a burst");
        check(apply(std::string(R"({"type":"stamp","kind":"clap",)") + from, now), "C-9 holds for a stamp");
        check(apply(std::string(R"({"type":"comment","text":"c",)") + from, now), "C-9 holds for a comment");
    }
    check(!holds(presenter_overlay_checks, true, Message{MessageType::reaction_burst, {{"good", -1}}}, Millis{0}), "C-9 broken by a negative burst");
    check(!presenter_overlay_holds(state, 100000), "C-9 broken by stamps past their time");
    state.reset();
    state.apply({MessageType::reaction_burst, {{"good", 1}, {"stamps", Json::object()}}}, 0);
    check(presenter_overlay_holds(state, 0), "C-9 holds after a reset");
}

void poll() {
    // C-10, with the longest choice (60 characters, 180 bytes)
    std::string sixty;
    for (int i = 0; i < 60; ++i) sixty += "あ";
    const auto good = PollDraft{"Q", {sixty, "B"}, true}.build("p");
    check(holds(presenter_poll_checks, good, "p"), "C-10 holds");
    const auto broken = [&](const char* field, Json value) {
        auto message = good; message[field] = std::move(value);
        return !holds(presenter_poll_checks, message, "p");
    };
    check(broken("type", "poll.close") && broken("question", "") && broken("multi", "yes"), "C-10 broken by a field");
    check(broken("choices", {"A"}) && broken("choices", {"1", "2", "3", "4", "5", "6", "7"}), "C-10 broken by the number of choices");
    check(broken("choices", {"A", ""}) && broken("choices", {"A", sixty + "あ"}), "C-10 broken by a choice's length");
}

struct NoEncoder final : VideoEncoder {
    void configure(const StreamSettings&, Sink) override {}
    void encode(const VideoFrame&, bool) override {}
    void stop() override {}
};

void keyframe() {
    // C-11: broken only by another result type, which does not compile.
    NoEncoder encoder;
    VideoPipeline pipeline(encoder);
    const std::span<const std::byte> packet;
    check(holds(presenter_keyframe_checks, pipeline.on_rtcp(packet), packet), "C-11 holds");
    using Post = decltype(presenter_keyframe_checks.post);
    static_assert(std::is_invocable_v<Post, bool, decltype(packet)> && !std::is_invocable_v<Post, int, decltype(packet)>);
}
}

int main() { return run([] { link(); reconnecting(); overlay(); poll(); keyframe(); }); }
