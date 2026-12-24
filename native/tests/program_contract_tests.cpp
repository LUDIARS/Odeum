// Domain: program-production
#include "contract_check.hpp"
#include "core/amf0.hpp"
#include "core/audio_mixer.hpp"
#include "core/rtmp_publisher.hpp"
#include "../../contracts/program-ack.contract.hpp"
#include "../../contracts/program-chunk.contract.hpp"
#include "../../contracts/program-flv.contract.hpp"
#include "../../contracts/program-handshake.contract.hpp"
#include "../../contracts/program-layout.contract.hpp"
#include "../../contracts/program-mixer.contract.hpp"
#include "../../contracts/program-publish.contract.hpp"
#include "../../contracts/program-reconnect.contract.hpp"
#include "../../contracts/program-settings.contract.hpp"
#include "../../contracts/program-stale-input.contract.hpp"
using namespace odeum::program;
using namespace odeum::contracts;

// Each contract is held against what the programme really returns, then against a broken result.
namespace {
using Bytes = std::vector<std::byte>;
Bytes bytes(std::initializer_list<int> values) {
    Bytes out;
    for (const int v : values) out.push_back(static_cast<std::byte>(v));
    return out;
}

void picture() {
    // C-18, at a size whose halves are odd
    const std::array<bool, input_count> connected{true, false, true, false};
    const auto at = [&](SceneMode mode) { return layout({mode, 1}, connected, 1282, 722); };
    for (const auto mode : {SceneMode::full, SceneMode::quad, SceneMode::standby, SceneMode::ended})
        check(holds(program_layout_checks, at(mode), Scene{mode, 1}), "C-18 holds");
    check(!holds(program_layout_checks, at(SceneMode::full), Scene{SceneMode::standby, 0}) &&
          !holds(program_layout_checks, at(SceneMode::full), Scene{SceneMode::quad, 0}) &&
          !holds(program_layout_checks, at(SceneMode::ended), Scene{SceneMode::full, 0}), "C-18 broken by the number of tiles");
    auto odd = at(SceneMode::quad);
    --odd.tiles.back().area.width;
    check(!holds(program_layout_checks, odd, Scene{SceneMode::quad, 0}), "C-18 broken by an odd edge");

    // C-27 (InputPipeline needs the desktop build): the limit itself is still fresh.
    const std::optional<Nv12Picture> taken = Nv12Picture{2, 2, nullptr, 1000};
    check(holds(program_stale_input_checks, std::optional<Nv12Picture>{}, std::int64_t{9000000}, std::int64_t{1}) &&
          holds(program_stale_input_checks, taken, std::int64_t{501000}, std::int64_t{500}), "C-27 holds");
    check(!holds(program_stale_input_checks, taken, std::int64_t{501001}, std::int64_t{500}), "C-27 broken by an old picture");
}

void sound() {
    // C-19, with inputs that add up past full scale
    AudioMixer mixer;
    const std::vector<float> loud(mix_frame_floats, -0.9f);
    for (int i = 0; i < input_count; ++i) mixer.push(i, loud);
    const auto mixed = mixer.mix({SceneMode::quad, 0}, {}, 2.0);
    check(holds(program_mixer_checks, mixed), "C-19 holds");
    for (const float sample : {-1.1f, 1.1f}) {
        auto broken = mixed; broken[7] = sample;
        check(!holds(program_mixer_checks, broken), "C-19 broken by a clipped sample");
    }
    check(!holds(program_mixer_checks, std::vector<float>(960)), "C-19 broken by a short frame");
}

void stream() {
    // C-20: main, and high with its extension
    for (const int profile : {77, 100}) {
        const AvcParameterSets sets{bytes({0x67, profile, 0, 40, 1}), bytes({0x68, 1})};
        const auto tag = avc_sequence_header(sets);
        check(holds(program_flv_checks, tag, sets), "C-20 holds");
        for (const std::size_t at : {0, 1, 5, 6, 9, 10}) {
            auto broken = tag; broken.body[at] ^= std::byte{0x40};
            check(!holds(program_flv_checks, broken, sets), "C-20 broken");
        }
        check(!holds(program_flv_checks, FlvTag{}, sets), "C-20 broken by an empty tag");
    }

    // C-21: more bytes than the handshake takes, then a server of another version
    const std::array<std::byte, rtmp_random_size> random{};
    Bytes server(1 + 2 * rtmp_handshake_size + 9), out;
    server[0] = std::byte{rtmp_version};
    RtmpHandshake handshake(0, random);
    check(holds(program_handshake_checks, handshake.feed(server, out)), "C-21 holds");
    check(!holds(program_handshake_checks, std::size_t{2 + 2 * rtmp_handshake_size}), "C-21 broken");
    const auto old = bytes({6});
    check(refuses<RtmpError>([&] { RtmpHandshake(0, random).feed(old, out); }, program_handshake_refusal), "C-21 refusal code");
    check(!program_handshake_refusal(RtmpError("invalid_chunk", "")), "C-21 broken by another code");

    // C-22: the result is broken only by another type, which does not compile.
    const PublishTarget target{"rtmps://h:443/live2", "live2", "key"};
    RtmpPublisher publisher(target, 0, random);
    const auto handshaken = std::span<const std::byte>(server).first(1 + 2 * rtmp_handshake_size);
    check(holds(program_publish_checks, publisher.receive(handshaken), handshaken), "C-22 holds");
    using PublishPost = decltype(program_publish_checks.post);
    static_assert(std::is_invocable_v<PublishPost, Bytes, decltype(handshaken)> && !std::is_invocable_v<PublishPost, std::string, decltype(handshaken)>);
    Bytes refusal;
    ChunkWriter().write(3, {rtmp_type::command_amf0, 0, 0, amf0_encode({Amf0Value::of("_error"), Amf0Value::of(1.0), Amf0Value::null()})}, refusal);
    check(refuses<RtmpError>([&] { publisher.receive(refusal); }, program_publish_refusal) &&
          refuses<RtmpError>([&] { RtmpPublisher(target, 0, random).receive(old); }, program_publish_refusal), "C-22 refusal codes");
    check(!program_publish_refusal(RtmpError("not_publishing", "")), "C-22 broken by another code");

    // C-23
    for (const std::uint8_t id : {2, 63}) {
        ChunkWriter().write(id, set_chunk_size_message(4096), out);
        check(holds(program_chunk_checks, id), "C-23 holds");
    }
    for (const std::uint8_t id : {1, 64}) {
        check(!holds(program_chunk_checks, id), "C-23 broken");
        check(refuses<RtmpError>([&] { ChunkWriter().write(id, set_chunk_size_message(1), out); }, program_chunk_refusal), "C-23 refusal code");
    }
    check(!program_chunk_refusal(RtmpError("timeout", "")), "C-23 broken by another code");

    // C-24: broken only by another result type, which does not compile.
    AckWindow window;
    window.window(1000);
    for (const std::size_t received : {600, 600}) check(holds(program_ack_checks, window.received(received), received), "C-24 holds");
    using AckPost = decltype(program_ack_checks.post);
    static_assert(std::is_invocable_v<AckPost, std::optional<std::uint32_t>, std::size_t> &&
                  !std::is_invocable_v<AckPost, std::optional<std::uint64_t>, std::size_t>);
}

void operation() {
    // C-25: up to the ceiling, then after a stop
    PublishSupervisor supervisor;
    supervisor.start();
    for (int i = 0; i < 8; ++i) check(holds(program_reconnect_checks, supervisor.failed(0), Millis{0}), "C-25 holds");
    supervisor.stop();
    check(holds(program_reconnect_checks, supervisor.failed(0), Millis{0}), "C-25 holds after a stop");
    for (const Millis delay : {-1, 999, 30001}) check(!holds(program_reconnect_checks, delay, Millis{0}), "C-25 broken");

    // C-26
    const ProgramSettings good;
    validate(good);
    check(holds(program_settings_checks, good), "C-26 holds");
    const auto broken = [&](auto change) {
        auto settings = good; change(settings);
        return !holds(program_settings_checks, settings);
    };
    check(broken([](auto& s) { s.video_bitrate_kbps = 5999; }) && broken([](auto& s) { s.video_bitrate_kbps = 10001; }) &&
          broken([](auto& s) { s.keyframe_interval_s = 0; }) && broken([](auto& s) { s.keyframe_interval_s = 5; }) &&
          broken([](auto& s) { s.b_frames = -1; }) && broken([](auto& s) { s.b_frames = 3; }) &&
          broken([](auto& s) { s.volume = -0.1; }) && broken([](auto& s) { s.volume = 2.1; }), "C-26 broken");
}
}

int main() { return run([] { picture(); sound(); stream(); operation(); }); }
