// Domain: remote-runner
#pragma once
// ICE servers for remote play: STUN from the environment, Cloudflare TURN
// credentials (fetched by the caller over HTTPS) and what the peer may use.
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace odeum::remote_play {

struct IceServer {
    std::vector<std::string>   urls;
    std::optional<std::string> username;
    std::optional<std::string> credential;
};

constexpr const char* kDefaultStun = "stun:stun.cloudflare.com:3478";
constexpr int         kTurnTtlSec  = 86400;

/// Comma-separated stun: / stuns: URLs, or the default when none is usable.
std::vector<IceServer> stun_servers(const std::optional<std::string>& env_value);

/// Cloudflare's generate-ice-servers response (JSON text) -> its TURN entries.
/// Entries without username / credential and URLs on port 53 are dropped;
/// malformed text yields none.
std::vector<IceServer> parse_turn_response(const std::string& json_text);

/// What our own peer can use: stun: and UDP turn:, one URL each.
std::vector<IceServer> for_peer(const std::vector<IceServer>& servers);

/// The credentials request for a TURN key: {url, body}. The caller adds
/// "Authorization: Bearer <token>" and sends it; the token never enters here.
std::pair<std::string, std::string> turn_request(const std::string& key_id,
                                                 const std::string& api = "https://rtc.live.cloudflare.com/v1/turn/keys");

} // namespace odeum::remote_play
