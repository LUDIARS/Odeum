// Domain: ai-lesson
#include "connection.hpp"
#include "admission.hpp"
#include "assets.hpp"
#include "console_guard.hpp"
#include "http_query.hpp"
#include "input_limits.hpp"
#include "prep_sheet.hpp"
#include <odeum/service_health.hpp>

namespace odeum::lesson {
namespace beast = boost::beast;
namespace http = beast::http;
namespace {
std::string asset_media_type(const Asset& asset) {
    const bool text = asset.content_type.starts_with("text/") || asset.content_type == "application/json";
    return std::string(asset.content_type) + (text ? "; charset=utf-8" : "");
}

unsigned http_status(const std::string& code) {
    if (code == "tool_unlinked") return 401;
    if (code == "forbidden_role" || code == "ejected") return 403;
    if (code == "class_not_found" || code == "unknown_plot" || code == "link_not_found") return 404;
    if (code == "not_assigned") return 409;
    if (code == "rate_limited") return 429;
    return 400;
}
std::string_view bearer(std::string_view authorization) {
    constexpr std::string_view scheme = "Bearer ";
    return authorization.size() > scheme.size() && beast::iequals(authorization.substr(0, scheme.size()), scheme)
        ? authorization.substr(scheme.size()) : std::string_view();
}
bool student_page(std::string_view path) { return path == "/lesson" || path.starts_with("/web/"); }
bool console_page(std::string_view path) { return path == "/console" || path.starts_with("/web/"); }
bool forwarded(const http::request<http::string_body>& request) {
    for (const auto& header : request) {
        const auto name = header.name_string();
        if (beast::iequals(name, "forwarded") || beast::iequals(name, "x-real-ip") || beast::iequals(name, "cf-connecting-ip")
            || (name.size() > 12 && beast::iequals(name.substr(0, 12), "x-forwarded-"))) return true;
    }
    return false;
}
std::string optional_query(const std::map<std::string, std::string>& query, const char* key) {
    const auto found = query.find(key);
    return found == query.end() ? std::string() : found->second;
}
}

void Connection::respond(unsigned status, const Json& body) {
    auto result = std::make_shared<http::response<http::string_body>>(static_cast<http::status>(status), 11);
    result->set(http::field::content_type, "application/json; charset=utf-8");
    result->set(http::field::cache_control, "no-store"); result->keep_alive(false);
    result->body() = body.dump(); result->prepare_payload();
    http::async_write(ws_.next_layer(), *result, [self = shared_from_this(), result](beast::error_code, std::size_t) { self->close(); });
}
void Connection::respond_bytes(std::string body, std::string_view content_type, std::string_view disposition, bool page) {
    auto result = std::make_shared<http::response<http::string_body>>(http::status::ok, 11);
    result->set(http::field::content_type, content_type);
    result->set(http::field::cache_control, page ? "no-cache" : "no-store");
    result->set("X-Content-Type-Options", "nosniff");
    result->set("Referrer-Policy", "no-referrer");
    if (!disposition.empty()) result->set(http::field::content_disposition, disposition);
    if (page) {
        result->set("Content-Security-Policy",
            "default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self' ws: wss:; img-src 'self' data:; base-uri 'none'; form-action 'none'");
        result->set("Permissions-Policy", "microphone=(self), camera=(), geolocation=()");
    }
    result->keep_alive(false); result->body() = std::move(body); result->prepare_payload();
    http::async_write(ws_.next_layer(), *result, [self = shared_from_this(), result](beast::error_code, std::size_t) { self->close(); });
}
// Routes both listeners share: health and the prep sheet download.
bool Connection::serve_shared(const Request&, const std::string& path, const std::map<std::string, std::string>& query) {
    if ((path == "/api/health" || path == "/health") && query.empty()) { respond(200, service_health("odeum-lesson")); return true; }
    if (path == "/v1/prep.pptx") {
        const auto plot = server_.school().plot(optional_query(query, "plot"));
        if (!plot || query.size() != 1) throw ProtocolError("unknown_plot", "Unknown course");
        const auto model = make_provisional_model();
        respond_bytes(write_pptx(build_prep_sheet(*plot, build_timeline(*plot, *model))),
            "application/vnd.openxmlformats-officedocument.presentationml.presentation",
            "attachment; filename=\"" + plot->id + "-prep.pptx\"", false);
        return true;
    }
    return false;
}
void Connection::route() {
    try {
        const auto& request = parser_.get();
        // POST exists only for tools, and only on the students' listener (see route_tool).
        const bool tool_post = !console_ && request.method() == http::verb::post && request.target().starts_with("/v1/tool/");
        if (request.method() != http::verb::get && !tool_post) { respond(405, {{"error", "method_not_allowed"}}); return; }
        if (console_) route_console(request); else route_students(request);
    } catch (const ProtocolError& error) { respond(http_status(error.code), {{"error", error.code}}); }
    catch (const std::exception&) { respond(400, {{"error", "invalid_request"}}); }
}
void Connection::route_students(const Request& request) {
    const std::string authority(request[http::field::host]), origin(request[http::field::origin]);
    // Everything on this listener is served by this service to its own pages: same-origin only.
    if (!server_.config().web_access.allows_same_origin(authority, origin)) { respond(403, {{"error", "web_access_denied"}}); return; }
    const auto target = relay::parse_target(std::string(request.target()));
    if (!target) { respond(400, {{"error", "invalid_request"}}); return; }
    if (target->path.starts_with("/v1/tool/")) { route_tool(request, target->path); return; }
    if (serve_shared(request, target->path, target->query)) return;
    if (student_page(target->path)) {
        if (const auto asset = find_asset(target->path)) { respond_bytes(std::string(asset->body), asset_media_type(*asset), {}, true); return; }
    }
    if (target->path != "/v1/join") { respond(404, {{"error", "not_found"}}); return; }
    const auto code = target->query.find("code"), name = target->query.find("name");
    if (code == target->query.end() || name == target->query.end()) throw ProtocolError("invalid_request", "Join code and name required");
    // Resolve after the upgrade so the page can show why it was refused.
    upgrade(request, [this, code = code->second, name = name->second, resume = optional_query(target->query, "resume")] {
        const auto now = monotonic_ms();
        auto& school = server_.school();
        class_ = school.resolve(code, now);
        auto& classroom = school.classroom(class_);
        // The relay's guest rule: 1-32 scalars, trimmed, no control characters.
        const auto admission = classroom.admit(relay::guest_ticket(class_, name).name, resume);
        student_ = admission.student;
        server_.enter(class_, student_, this);
        joined_ = true;
        auto welcome = classroom.connect(student_, now);
        welcome.front().body["stt"] = server_.config().browser_stt ? "browser" : "none";
        // A page that reconnects (or reloads) learns whether this student's tools are still linked.
        if (school.tools().linked(class_, student_)) welcome.push_back(to_student(student_, school.tools().link_state(class_, student_)));
        server_.deliver(class_, welcome);
    });
}
// A tool on a participant's machine: plain request/response, so that a client with nothing but an
// HTTP stack can take part. The link code and the token are the credentials; neither is logged.
void Connection::route_tool(const Request& request, const std::string& path) {
    const bool post = request.method() == http::verb::post;
    const auto token = bearer(request[http::field::authorization]);
    if (path == "/v1/tool/state" && !post) { respond(200, server_.tool_state(token)); return; }
    if (!post || (path != "/v1/tool/pair" && path != "/v1/tool/progress")) { respond(404, {{"error", "not_found"}}); return; }
    // A JSON content type cannot be sent cross-site without a preflight this service never grants.
    if (!beast::iequals(request[http::field::content_type].substr(0, 16), "application/json")) throw ProtocolError("invalid_request", "JSON required");
    const auto body = parse_tool_body(request.body());
    respond(200, path == "/v1/tool/pair" ? server_.tool_pair(body) : server_.tool_progress(token, body));
}
void Connection::route_console(const Request& request) {
    ConsoleRequest guard;
    guard.peer_loopback = peer_loopback_;
    guard.forwarded = forwarded(request);
    guard.host = std::string(request[http::field::host]);
    guard.origin = std::string(request[http::field::origin]);
    guard.fetch_site = std::string(request["Sec-Fetch-Site"]);
    if (const auto decision = judge_console(guard, server_.config().console_port); decision != ConsoleDecision::allow) {
        respond(403, {{"error", "console_denied"}, {"reason", console_decision_name(decision)}});
        return;
    }
    const auto target = relay::parse_target(std::string(request.target()));
    if (!target) { respond(400, {{"error", "invalid_request"}}); return; }
    if (serve_shared(request, target->path, target->query)) return;
    if (console_page(target->path)) {
        if (const auto asset = find_asset(target->path)) { respond_bytes(std::string(asset->body), asset_media_type(*asset), {}, true); return; }
    }
    if (target->path != "/v1/console") { respond(404, {{"error", "not_found"}}); return; }
    if (!server_.console_token_matches(optional_query(target->query, "token"))) { respond(401, {{"error", "console_token_required"}}); return; }
    upgrade(request, [this] { server_.console_enter(this); joined_ = true; });
}
}
