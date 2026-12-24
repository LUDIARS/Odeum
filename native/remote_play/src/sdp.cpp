// Domain: remote-runner
#include "odeum/remote_play/sdp.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <map>
#include <sstream>
#include <vector>

namespace odeum::remote_play {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

/// "a=rtpmap:<pt> <rest>" -> pt and rest; false for anything else.
bool payload_line(const std::string& line, const std::string& prefix, int& pt, std::string& rest) {
    if (line.rfind(prefix, 0) != 0) return false;
    const auto space = line.find(' ', prefix.size());
    if (space == std::string::npos) return false;
    const std::string number = line.substr(prefix.size(), space - prefix.size());
    unsigned value = 0;
    const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), value);
    if (number.size() > 3 || error != std::errc{} || end != number.data() + number.size()) return false;
    pt   = static_cast<int>(value);
    rest = line.substr(space + 1);
    return pt <= 127;
}

int profile_score(const std::string& fmtp) {
    const auto        at      = fmtp.find("profile-level-id=");
    const std::string profile = at == std::string::npos ? std::string() : fmtp.substr(at + 17, 6);
    if (profile == "42e01f") return 4;
    if (profile.rfind("42e0", 0) == 0 || profile.rfind("42c0", 0) == 0) return 3;
    if (profile.rfind("4200", 0) == 0) return 2;
    return 0;
}

} // namespace

std::optional<OfferedVideo> pick_h264(const std::string& offer_sdp) {
    if (offer_sdp.size() > kMaxSdp) return std::nullopt;
    std::istringstream         in(offer_sdp);
    std::string                line;
    bool                       in_video = false;
    std::string                mid;
    std::vector<int>           h264;
    std::map<int, std::string> fmtp;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("m=", 0) == 0) {
            if (in_video) break;   // only the first video section counts
            if (line.rfind("m=video ", 0) == 0) {
                in_video = line.rfind("m=video 0 ", 0) != 0;   // port 0: rejected, offers nothing
                if (!in_video) break;
            }
            continue;
        }
        if (!in_video) continue;
        int         pt = 0;
        std::string rest;
        if (line.rfind("a=mid:", 0) == 0) mid = line.substr(6);
        else if (payload_line(line, "a=rtpmap:", pt, rest) && lower(rest) == "h264/90000") h264.push_back(pt);
        else if (payload_line(line, "a=fmtp:", pt, rest)) fmtp[pt] = lower(rest);
    }
    int best = -1, rank = 0;
    for (const int pt : h264) {
        const std::string& params = fmtp[pt];
        if (params.find("packetization-mode=1") == std::string::npos) continue;
        const int score = profile_score(params);
        if (score > rank) {
            rank = score;
            best = pt;
        }
    }
    if (best < 0 || mid.empty()) return std::nullopt;
    return OfferedVideo{mid, best};
}

bool rewrite_rtp_header(std::string& packet, int payload_type, std::uint32_t ssrc) {
    if (packet.size() < 12) return false;
    const auto byte = [&](std::size_t i) { return static_cast<unsigned>(static_cast<unsigned char>(packet[i])); };
    if ((byte(0) >> 6) != 2) return false;
    packet[1] = static_cast<char>((byte(1) & 0x80u) | (static_cast<unsigned>(payload_type) & 0x7fu));
    for (int i = 0; i < 4; ++i) packet[8 + i] = static_cast<char>((ssrc >> (24 - 8 * i)) & 0xffu);
    return true;
}

} // namespace odeum::remote_play
