// Domain: remote-runner
// odeum_remote_play (spec/feature/remote-play-library.md): the ffmpeg arguments, RTP header
// rewrite, H.264 choice from an offer, ICE helpers, key names, target limits, the WebRTC-less
// hub and argument quoting. WebRTC connections, ffmpeg and SendInput are not run here.
#include "odeum/remote_play/capture.hpp"
#include "odeum/remote_play/ice.hpp"
#include "odeum/remote_play/input.hpp"
#include "odeum/remote_play/sdp.hpp"
#include "odeum/remote_play/stream_hub.hpp"
#include "../remote_play/src/capture_process.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace odeum::remote_play;

namespace {

void check(bool condition, const char* description) {
    if (!condition) throw std::runtime_error(description);
}

bool has(const std::vector<std::string>& args, const std::string& a) {
    return std::find(args.begin(), args.end(), a) != args.end();
}

std::string after(const std::vector<std::string>& args, const std::string& flag) {
    const auto it = std::find(args.begin(), args.end(), flag);
    return it == args.end() || it + 1 == args.end() ? std::string() : *(it + 1);
}

void capture_arguments() {
    const auto args = capture_args({"amicii", "Amicii", 24, 3000000, ""}, 50000);
    check(after(args, "-i") == "pipe:0" && after(args, "-f") == "image2pipe" && has(args, "bmp"),
          "the encoder can only read frames supplied by the window capture");
    check(!has(args, "gdigrab") && !has(args, "title=Amicii") && !has(args, "desktop"), "no desktop capture input");
    check(has(args, "libx264") && has(args, "baseline") && has(args, "zerolatency"), "baseline low-latency H.264");
    check(has(args, "3000k"), "bitrate in kbps");
    check(after(args, "-g") == "24" && after(args, "-bf") == "0", "a key frame every second, no B frames");
    check(has(args, "rtp://127.0.0.1:50000?pkt_size=1200"), "RTP to the loopback port");
    const auto wild = clamped({"x", "w", 500, 1, ""});
    check(wild.fps == kMaxFps && wild.bitrate == kMinBitrate, "fps and bitrate are clamped");
}

void rtp_rewrite() {
    std::string p = {'\x80', '\xE0', '\x01', '\x02', 0, 0, 0, 9, 1, 2, 3, 4, 'x', 'y'};
    check(rewrite_rtp_header(p, 102, 0xAABBCCDDu), "rewrites RTP v2");
    check(static_cast<unsigned char>(p[1]) == (0x80u | 102u), "payload type set, marker kept");
    check(static_cast<unsigned char>(p[8]) == 0xAAu && static_cast<unsigned char>(p[11]) == 0xDDu, "SSRC set");
    check(p.substr(12) == "xy", "payload untouched");
    std::string short_packet(11, '\x80');
    check(!rewrite_rtp_header(short_packet, 96, 1), "too short");
    std::string not_v2(12, '\x40');
    check(!rewrite_rtp_header(not_v2, 96, 1), "not RTP v2");
}

void h264_choice() {
    const std::string offer =
        "v=0\r\n"
        "m=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=mid:a\r\na=rtpmap:111 opus/48000/2\r\n"
        "m=video 9 UDP/TLS/RTP/SAVPF 96 102 104 106\r\na=mid:1\r\n"
        "a=rtpmap:96 VP8/90000\r\n"
        "a=rtpmap:102 H264/90000\r\na=fmtp:102 packetization-mode=0;profile-level-id=42e01f\r\n"
        "a=rtpmap:104 H264/90000\r\na=fmtp:104 packetization-mode=1;profile-level-id=4d001f\r\n"
        "a=rtpmap:106 H264/90000\r\na=fmtp:106 level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f\r\n";
    const auto v = pick_h264(offer);
    check(v && v->mid == "1" && v->payload_type == 106, "constrained baseline with packetization-mode=1");
    check(!pick_h264("v=0\r\nm=video 9 UDP 96\r\na=mid:0\r\na=rtpmap:96 VP8/90000\r\n"), "no H.264");
    check(!pick_h264("v=0\r\nm=video 0 UDP 96\r\na=mid:0\r\na=rtpmap:96 H264/90000\r\n"
                     "a=fmtp:96 packetization-mode=1;profile-level-id=42e01f\r\n"),
          "a rejected section offers nothing");
    check(!pick_h264(std::string(kMaxSdp + 1, 'v')), "an oversized offer is not read");
}

void ice_helpers() {
    check(stun_servers(std::nullopt).at(0).urls.at(0) == kDefaultStun, "default STUN");
    const auto list = stun_servers(std::string(" stun:a:3478 , turn:x:1, stuns:b:5349"));
    check(list.size() == 2 && list[0].urls[0] == "stun:a:3478" && list[1].urls[0] == "stuns:b:5349", "STUN list");
    const auto turn = parse_turn_response(R"({"iceServers":[
        {"urls":["turn:t:3478?transport=udp","turn:t:53?transport=udp","turns:t:5349?transport=tcp","stun:s:3478"],
         "username":"u","credential":"c"},
        {"urls":"turn:no-credential:3478"}]})");
    check(turn.size() == 1 && turn[0].urls.size() == 2 && *turn[0].username == "u", "TURN entries, port 53 dropped");
    check(parse_turn_response("not json").empty() && parse_turn_response("{\"iceServers\":null}").empty(), "bad responses");
    const std::string deep(32000, '['), end(32000, ']');
    check(parse_turn_response("{\"iceServers\":[" + deep + end + "]}").empty(), "a deeply nested response is ignored");
    std::vector<IceServer> all = stun_servers(std::nullopt);
    all.insert(all.end(), turn.begin(), turn.end());
    const auto peer = for_peer(all);
    check(peer.size() == 2 && peer[1].urls[0] == "turn:t:3478?transport=udp" && *peer[1].credential == "c",
          "the peer gets STUN and UDP TURN only");
    const auto [url, body] = turn_request("key id", "https://api.test/keys");
    check(url == "https://api.test/keys/key%20id/credentials/generate-ice-servers", "TURN URL");
    check(body == "{\"ttl\":86400}", "TURN body");
}

void key_names() {
    check(virtual_key_of("A")->vk == 0x41 && virtual_key_of("7")->vk == 0x37, "letters and digits");
    check(virtual_key_of("F12")->vk == 0x7B && virtual_key_of("Enter")->vk == 0x0D, "named keys");
    check(virtual_key_of("Up")->extended && !virtual_key_of("Space")->extended, "extended flag");
    check(!virtual_key_of("a") && !virtual_key_of("F13") && !virtual_key_of("LWin") && !virtual_key_of(""), "unknown names");
}

void hub_contract() {
    auto hub = make_stream_hub({});
    std::string answer, err;
#ifdef ODEUM_REMOTE_PLAY_HAS_WEBRTC
    check(hub->available(), "a WebRTC build streams");
    check(!hub->open("v", {"t", "w", 30, 4000000, ""}, "v=0\r\n", {}, nullptr, answer, err) && err == "no_h264",
          "an offer without H.264 is refused");
    check(!hub->open("v", {"t", "w", 30, 4000000, ""}, std::string(kMaxSdp + 1, 'v'), {}, nullptr, answer, err) &&
              err == "sdp_too_large",
          "an oversized offer is refused");
#else
    check(!hub->available(), "no WebRTC in this build");
    check(!hub->open("v", {"t", "w", 30, 4000000, ""}, "v=0\r\n", {}, nullptr, answer, err) && err == "webrtc_unavailable",
          "refuses without WebRTC");
#endif
    check(hub->viewers("t") == 0, "no viewers");
    hub->close("nobody");
}

void quoting() {
    check(quote_windows_arg("plain") == "plain", "plain argument");
    check(quote_windows_arg("title=My Game") == "\"title=My Game\"", "spaces are quoted");
    check(quote_windows_arg("") == "\"\"", "empty argument");
    check(quote_windows_arg("a\"b") == "\"a\\\"b\"", "quotes are escaped");
    check(quote_windows_arg("dir\\ x\\") == "\"dir\\ x\\\\\"", "trailing backslashes doubled");
}

} // namespace

int main() {
    try {
        capture_arguments();
        rtp_rewrite();
        h264_choice();
        ice_helpers();
        key_names();
        hub_contract();
        quoting();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
