// Domain: remote-runner
#include "odeum/remote_play/ice.hpp"

#include <nlohmann/json.hpp>

#include <cctype>

namespace odeum::remote_play {
namespace {

constexpr std::size_t kMaxTurnResponse = 64 * 1024;

std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t") - b + 1);
}

/// "turn:host:53?transport=udp" / "turns:host:53" -> true.
bool on_port_53(const std::string& url) {
    const std::string base  = url.substr(0, url.find('?'));
    const auto        colon = base.rfind(':');
    return colon != std::string::npos && base.substr(colon + 1) == "53";
}

/// The array's items, or the value itself. Pointers into `v`: a copy of a value nested
/// tens of thousands deep would recurse until the stack runs out.
std::vector<const nlohmann::json*> as_list(const nlohmann::json& v) {
    if (!v.is_array()) return {&v};
    std::vector<const nlohmann::json*> items;
    items.reserve(v.size());
    for (const auto& item : v) items.push_back(&item);
    return items;
}

std::string encode_uri_component(const std::string& text) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string           out;
    for (const unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

} // namespace

std::vector<IceServer> stun_servers(const std::optional<std::string>& env_value) {
    std::vector<IceServer> out;
    if (env_value) {
        const std::string& s     = *env_value;
        std::size_t        start = 0;
        while (start <= s.size()) {
            const auto        end = s.find(',', start);
            const std::string url = trim(s.substr(start, end == std::string::npos ? std::string::npos : end - start));
            if (url.rfind("stun:", 0) == 0 || url.rfind("stuns:", 0) == 0) out.push_back({{url}, std::nullopt, std::nullopt});
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }
    if (out.empty()) out.push_back({{kDefaultStun}, std::nullopt, std::nullopt});
    return out;
}

std::vector<IceServer> parse_turn_response(const std::string& json_text) {
    std::vector<IceServer> out;
    if (json_text.size() > kMaxTurnResponse) return out;
    const auto body = nlohmann::json::parse(json_text, nullptr, false);
    if (body.is_discarded() || !body.is_object()) return out;
    const auto list = body.find("iceServers");
    if (list == body.end() || list->is_null()) return out;
    for (const auto* item : as_list(*list)) {
        const auto& entry = *item;
        if (!entry.is_object()) continue;
        const auto user = entry.find("username"), cred = entry.find("credential");
        if (user == entry.end() || !user->is_string() || cred == entry.end() || !cred->is_string()) continue;
        IceServer server;
        if (const auto urls = entry.find("urls"); urls != entry.end()) {
            for (const auto* url : as_list(*urls)) {
                if (!url->is_string()) continue;
                const auto text = url->get<std::string>();
                if (text.rfind("turn", 0) == 0 && !on_port_53(text)) server.urls.push_back(text);
            }
        }
        if (server.urls.empty()) continue;
        server.username   = user->get<std::string>();
        server.credential = cred->get<std::string>();
        out.push_back(std::move(server));
    }
    return out;
}

std::vector<IceServer> for_peer(const std::vector<IceServer>& servers) {
    std::vector<IceServer> out;
    for (const auto& s : servers) {
        for (const auto& url : s.urls) {
            const bool stun     = url.rfind("stun:", 0) == 0;
            const bool turn_udp = url.rfind("turn:", 0) == 0 && url.find("transport=tcp") == std::string::npos;
            if (!stun && !turn_udp) continue;
            IceServer one{{url}, std::nullopt, std::nullopt};
            if (s.username && !s.username->empty()) one.username = s.username;
            if (s.credential && !s.credential->empty()) one.credential = s.credential;
            out.push_back(std::move(one));
        }
    }
    return out;
}

std::pair<std::string, std::string> turn_request(const std::string& key_id, const std::string& api) {
    return {api + "/" + encode_uri_component(key_id) + "/credentials/generate-ice-servers",
            "{\"ttl\":" + std::to_string(kTurnTtlSec) + "}"};
}

} // namespace odeum::remote_play
