// Domain: remote-runner
#include "api_router.hpp"
#include "../adapters/log.hpp"
#include "../adapters/paths.hpp"
#include "../adapters/playlog_files.hpp"
#include "../core/app_view.hpp"
#include "web_assets.hpp"

namespace odeum::runner {
namespace {
constexpr std::size_t max_gaze_asset_bytes = 64u * 1024 * 1024;

bool prefixed(const std::vector<std::string>& s, std::initializer_list<const char*> head) {
    if (s.size() < head.size()) return false;
    std::size_t i = 0;
    for (const auto* h : head) if (s[i++] != h) return false;
    return true;
}

ServerResponse unauthorized() { return ServerResponse::error(401, "unauthorized"); }

ServerResponse invalid_json() { return ServerResponse::error(400, "invalid_json", "the request body is not valid JSON"); }

ServerResponse start_failure(const RunnerError& error) {
    switch (error.kind()) {
        case RunnerError::Kind::busy: return ServerResponse::error(409, "app_busy", error.what());
        case RunnerError::Kind::not_configured: return ServerResponse::error(409, "not_configured", error.what());
        case RunnerError::Kind::start_failed: break;
    }
    return ServerResponse::error(500, "start_failed", error.what());
}

ServerResponse rtc_failure(const RtcError& error) {
    switch (error.kind) {
        case RtcError::Kind::invalid_offer: return ServerResponse::error(400, "invalid_request", error.message);
        case RtcError::Kind::limit_exceeded: return ServerResponse::error(503, "limit_exceeded", error.message);
        case RtcError::Kind::media_failed: break;
    }
    return ServerResponse::error(502, "media_failed", error.message);
}

std::optional<Json> json_body(const ServerRequest& request) { return try_parse_json(request.body, http_body_limits); }
}

void ApiRouter::authenticated(const ServerRequest& request, Reply reply, std::function<void(const VerifiedUser&)> next) {
    const auto token = bearer_token(request.header("authorization").value_or(""));
    deps_.auth.verify(token, [reply, next = std::move(next)](std::optional<VerifiedUser> user) {
        if (!user) return reply(unauthorized());
        next(*user);
    });
}

void ApiRouter::handle(const ServerRequest& request, Reply reply) {
    const auto segments = path_segments(request.path);
    if (!segments) return reply(ServerResponse::text(400, "Bad Request"));
    const auto& s = *segments;
    const bool get = request.method == "GET" || request.method == "HEAD";

    if (get && request.path == "/api/health") {
        return reply(ServerResponse::json(200, Json{{"ok", true}, {"status", "ok"}, {"service", "odeum-runner"}, {"version", deps_.service_version}, {"apps", deps_.registry.configs().size()}}));
    }
    if (get && request.path == "/api/video/encoder") {
        return authenticated(request, reply, [this, reply](const VerifiedUser&) {
            const bool forced = deps_.encoder_env_set;
            deps_.media.encoder([reply, forced](Encoder e) { reply(ServerResponse::json(200, Json{{"encoder", encoder_name(e)}, {"forced", forced}})); });
        });
    }
    if (prefixed(s, {"api", "apps"})) {
        return authenticated(request, reply, [this, request, reply, s](const VerifiedUser& user) {
            if (!apps(request, s, user, reply)) serve_static(request, reply);
        });
    }
    auto guarded = [&](std::function<bool(const std::vector<std::string>&)> route) {
        authenticated(request, reply, [this, request, reply, s, route](const VerifiedUser&) {
            if (!route(s)) serve_static(request, reply);
        });
    };
    if (prefixed(s, {"api", "settings"})) return guarded([this, request, reply](const std::vector<std::string>& seg) { return settings(request, seg, reply); });
    if (prefixed(s, {"api", "unity"})) {
        return guarded([this, request, reply](const std::vector<std::string>& seg) {
            return seg.size() == 4 && deps_.unity.handle(request, seg[2], seg[3], reply);
        });
    }
    if (prefixed(s, {"api", "playlogs"})) return guarded([this, request, reply](const std::vector<std::string>& seg) { return playlogs(request, seg, reply); });
    if (deps_.farm && prefixed(s, {"api", "farm"}) && farm(request, s, reply)) return;
    serve_static(request, reply);
}

std::optional<ServerResponse> ApiRouter::refusal(const ServerRequest& request, const AppConfig& app, const VerifiedUser& user, Use use) {
    if (!deps_.control.may_operate(app.id, request.header("x-custos-client"))) {
        return ServerResponse::error(409, "spectating", "another user is playing this app");
    }
    if (use == Use::process || !deps_.farm || !app.capture || !app.capture->android_serial) return std::nullopt;
    auto& pool = *deps_.farm->pool;
    const auto device = pool.device_id("android", *app.capture->android_serial);
    if (!device) return std::nullopt;  // a device the farm does not manage
    try {
        if (use == Use::stop_on_device) {
            // Whoever may use the device may stop what was left on it, also after the lease has ended.
            if (!pool.leased_to_another(*device, user.id)) return std::nullopt;
            return ServerResponse::error(409, "device_unavailable", "another user has reserved " + *device);
        }
        const auto body = json_body(request);
        const auto lease = body && body->is_object() ? body->value("leaseId", Json()) : Json();
        if (!lease.is_string()) return ServerResponse::error(409, "lease_required", "reserve " + *device + " and pass its leaseId");
        pool.check_lease(*device, user.id, lease.get<std::string>());
    } catch (const FarmError& error) {
        return ServerResponse::error(error.status(), error.code());
    } catch (const std::exception&) {
        log::error("device-farm", "device farm operation failed");
        return ServerResponse::error(503, "farm_storage_unavailable");
    }
    return std::nullopt;
}

bool ApiRouter::apps(const ServerRequest& request, const std::vector<std::string>& s, const VerifiedUser& user, Reply reply) {
    const bool get = request.method == "GET" || request.method == "HEAD";
    const bool post = request.method == "POST";
    // /api/apps
    if (get && (s.size() == 2 || (s.size() == 3 && s[2].empty()))) {
        Json items = Json::array();
        for (const auto& app : deps_.registry.configs()) items.push_back(Json{{"config", redact(app)}, {"status", to_json(*deps_.registry.status(app.id))}});
        reply(ServerResponse::json(200, Json{{"apps", items}}));
        return true;
    }
    // /api/apps/_/rtc/ice-servers | diagnostic
    if (get && s.size() == 5 && s[2] == "_" && s[3] == "rtc") {
        if (s[4] == "ice-servers") {
            deps_.ice.get([reply](std::vector<IceServer> servers) { reply(ServerResponse::json(200, Json{{"iceServers", to_json(servers)}})); });
            return true;
        }
        if (s[4] == "diagnostic") {
            reply(ServerResponse::json(200, Json{{"sessions", deps_.rtc ? deps_.rtc->diagnostics() : Json::array()}}));
            return true;
        }
    }
    if (s.size() < 3) return false;
    const auto& id = s[2];
    const auto* config = deps_.registry.config(id);
    auto unknown = [&] { reply(ServerResponse::error(404, "unknown_app", "no app is registered as " + id)); };
    if (get && s.size() == 3) {
        if (!config) { unknown(); return true; }
        reply(ServerResponse::json(200, Json{{"config", redact(*config)}, {"status", to_json(*deps_.registry.status(id))}}));
        return true;
    }
    if (get && s.size() == 4 && s[3] == "status") {
        const auto* status = deps_.registry.status(id);
        if (!status) { unknown(); return true; }
        reply(ServerResponse::json(200, to_json(*status)));
        return true;
    }
    if (!post) return false;
    if (s.size() == 4 && (s[3] == "build" || s[3] == "run" || s[3] == "test")) {
        if (!config) { unknown(); return true; }
        if (auto refused = refusal(request, *config, user, s[3] == "build" ? Use::process : Use::start_on_device)) {
            reply(std::move(*refused));
            return true;
        }
        try {
            if (s[3] == "build") reply(ServerResponse::json(200, Json{{"ok", true}, {"buildId", deps_.runner.start_build(*config)}}));
            else if (s[3] == "test") reply(ServerResponse::json(200, Json{{"ok", true}, {"testId", deps_.runner.start_test(*config)}}));
            else {
                const auto run_id = deps_.runner.start_run(*config);
                const auto pid = deps_.runner.run_pid(id);
                reply(ServerResponse::json(200, Json{{"ok", true}, {"runId", run_id}, {"pid", pid ? Json(*pid) : Json(nullptr)}}));
            }
        } catch (const RunnerError& error) {
            reply(start_failure(error));
        } catch (const std::exception& error) {
            reply(ServerResponse::error(500, "start_failed", error.what()));
        }
        return true;
    }
    // What runs is told by `ops` in the status; the result of a stopped one is "cancelled".
    if (s.size() == 5 && s[4] == "cancel" && (s[3] == "build" || s[3] == "test")) {
        if (!config) { unknown(); return true; }
        if (auto refused = refusal(request, *config, user, s[3] == "build" ? Use::process : Use::stop_on_device)) {
            reply(std::move(*refused));
            return true;
        }
        std::optional<std::string> op_id;
        if (!request.body.empty()) {
            const auto body = json_body(request);
            if (!body) { reply(invalid_json()); return true; }
            const auto given = body->is_object() ? body->find("opId") : body->end();
            if (!body->is_object() || (given != body->end() && !given->is_string())) {
                reply(ServerResponse::error(400, "invalid_request", "opId must be a string"));
                return true;
            }
            if (given != body->end()) op_id = given->get<std::string>();
        }
        reply(ServerResponse::json(200, Json{{"ok", deps_.runner.stop(id, s[3] == "build" ? RunnerKind::build : RunnerKind::test, op_id)}}));
        return true;
    }
    if (s.size() == 4 && s[3] == "kill") {
        if (!config) { unknown(); return true; }
        if (auto refused = refusal(request, *config, user, Use::stop_on_device)) {
            reply(std::move(*refused));
            return true;
        }
        reply(ServerResponse::json(200, Json{{"ok", deps_.runner.kill(id)}}));
        return true;
    }
    if (s.size() == 4 && s[3] == "screenshot") {
        if (!config) { unknown(); return true; }
        if (!config->in_app_bridge && !config->capture) {
            reply(ServerResponse::error(409, "not_configured", "app has neither inAppBridge nor capture config"));
            return true;
        }
        deps_.screenshots.capture(*config, [reply](PngResult result) {
            if (!png_ok(result)) return reply(ServerResponse::error(502, "capture_failed", std::get<1>(result)));
            ServerResponse response{200, "image/png", std::move(std::get<0>(result)), {}};
            reply(std::move(response));
        });
        return true;
    }
    if (s.size() == 5 && s[3] == "rtc" && s[4] == "offer") {
        if (!config) { unknown(); return true; }
        if (!config->capture && !config->in_app_bridge) {
            reply(ServerResponse::error(409, "not_configured", "app has neither capture nor inAppBridge config"));
            return true;
        }
        const auto body = json_body(request);
        if (!body) { reply(invalid_json()); return true; }
        const auto sdp = body->is_object() && body->contains("sdp") && (*body)["sdp"].is_string() ? (*body)["sdp"].get<std::string>() : std::string();
        if (sdp.empty()) { reply(ServerResponse::error(400, "sdp_required", "sdp must be a non-empty string")); return true; }
        if (!deps_.rtc) { reply(ServerResponse::error(502, "media_failed", "WebRTC is not available in this build")); return true; }
        deps_.rtc->create_session(*config, sdp, [reply](RtcResult result) {
            if (auto* error = std::get_if<RtcError>(&result)) return reply(rtc_failure(*error));
            const auto& answer = std::get<RtcAnswer>(result);
            Json out{{"ok", true}, {"sessionId", answer.session_id}, {"sdp", answer.sdp}, {"type", answer.type}};
            if (answer.audio_error) out["audioError"] = *answer.audio_error;
            reply(ServerResponse::json(200, out));
        });
        return true;
    }
    if (s.size() == 5 && s[3] == "rtc" && s[4] == "close") {
        const auto body = json_body(request);
        if (!body) { reply(invalid_json()); return true; }
        const auto session = body->is_object() && body->contains("sessionId") && (*body)["sessionId"].is_string() ? (*body)["sessionId"].get<std::string>() : std::string();
        if (session.empty()) { reply(ServerResponse::error(400, "invalid_request", "sessionId must be a non-empty string")); return true; }
        reply(ServerResponse::json(200, Json{{"ok", deps_.rtc && deps_.rtc->close_session(session)}}));
        return true;
    }
    return false;
}

bool ApiRouter::settings(const ServerRequest& request, const std::vector<std::string>& s, Reply reply) {
    if (s.size() != 3 || s[2] != "stream") return false;
    if (request.method == "GET" || request.method == "HEAD") {
        reply(ServerResponse::json(200, Json{{"ok", true}, {"prefs", deps_.prefs.to_json()}}));
        return true;
    }
    if (request.method != "PUT") return false;
    const auto body = json_body(request);
    if (!body) {
        reply(invalid_json());
        return true;
    }
    if (!(body->is_object() || body->is_array())) {
        reply(ServerResponse::error(400, "invalid_request", "the request body must be an object"));
        return true;
    }
    auto patch = parse_stream_prefs_patch(*body);
    if (auto* message = std::get_if<std::string>(&patch)) {
        reply(ServerResponse::error(400, "invalid_request", *message));
        return true;
    }
    deps_.prefs.apply(std::get<StreamPrefsPatch>(patch));
    reply(ServerResponse::json(200, Json{{"ok", true}, {"prefs", deps_.prefs.to_json()}}));
    return true;
}

bool ApiRouter::playlogs(const ServerRequest& request, const std::vector<std::string>& s, Reply reply) {
    if (request.method != "GET" && request.method != "HEAD") return false;
    if (s.size() == 2 || (s.size() == 3 && s[2].empty())) {
        std::optional<std::string> app_id;
        if (auto it = request.query.find("appId"); it != request.query.end() && !it->second.empty()) app_id = it->second;
        Json logs = Json::array();
        for (const auto& entry : list_play_logs(deps_.playlog_dir, app_id)) logs.push_back(to_json(entry));
        reply(ServerResponse::json(200, Json{{"logs", logs}}));
        return true;
    }
    if (s.size() == 4) {
        const auto body = read_play_log(deps_.playlog_dir, s[2], s[3]);
        if (!body) reply(ServerResponse::error(404, "not_found", "no such play log"));
        else reply(ServerResponse{200, "application/x-ndjson; charset=utf-8", *body, {}});
        return true;
    }
    return false;
}

bool ApiRouter::farm(const ServerRequest& request, const std::vector<std::string>& s, Reply reply) {
    auto& farm = *deps_.farm;
    // Disk paths, bearer tokens and request bodies are not part of diagnostics.
    auto guard = [reply](const std::function<void()>& action) {
        try {
            action();
        } catch (const FarmError& error) {
            reply(ServerResponse::error(error.status(), error.code()));
        } catch (const std::exception&) {
            log::error("device-farm", "device farm operation failed");
            reply(ServerResponse::error(503, "farm_storage_unavailable"));
        }
    };
    auto body = [text = request.body]() {
        auto parsed = try_parse_json(text, http_body_limits);
        if (!parsed) throw FarmError("invalid_body", 400);
        return *parsed;
    };
    if (request.method == "POST" && s.size() == 5 && s[2] == "hosts" && s[4] == "report") {
        const auto host_id = s[3];
        if (!farm.host_auth->verify(host_id, request.header("authorization").value_or(""))) {
            reply(ServerResponse::error(401, "unauthorized_host"));
            return true;
        }
        guard([&] { reply(ServerResponse::json(200, Json{{"devices", farm.pool->report(host_id, parse_host_report(body()))}})); });
        return true;
    }
    if (s.size() < 3 || s[2] != "devices") return false;
    const bool list = (request.method == "GET" || request.method == "HEAD") && s.size() == 3;
    const bool lease = request.method == "POST" && s.size() == 5 && s[4] == "lease";
    const bool lease_op = request.method == "POST" && s.size() == 6 && s[4] == "lease" && (s[5] == "renew" || s[5] == "release");
    authenticated(request, reply, [this, request, reply, s, list, lease, lease_op, guard, body](const VerifiedUser& user) {
        auto& farm = *deps_.farm;
        if (list) return guard([&] { reply(ServerResponse::json(200, Json{{"devices", farm.pool->list()}})); });
        if (lease) return guard([&] { auto ttl = parse_acquire(body()); reply(ServerResponse::json(201, farm.pool->acquire(s[3], user.id, ttl))); });
        if (lease_op && s[5] == "renew") return guard([&] { auto [id, ttl] = parse_renew(body()); reply(ServerResponse::json(200, farm.pool->renew(s[3], user.id, id, ttl))); });
        if (lease_op) return guard([&] { auto id = parse_release(body()); reply(ServerResponse::json(200, farm.pool->release(s[3], user.id, id))); });
        serve_static(request, reply);
    });
    return true;
}

void ApiRouter::serve_static(const ServerRequest& request, Reply reply) {
    if (request.method != "GET" && request.method != "HEAD") return reply(ServerResponse::not_found());
    if (const auto* asset = find_web_asset(request.path)) {
        return reply(ServerResponse{200, std::string(asset->content_type), std::string(asset->body), {}});
    }
    if (const auto gaze = gaze_asset(request.path)) {
        if (auto data = read_file_limited(from_path(to_path(deps_.gaze_assets_dir) / to_path(gaze->relative)), max_gaze_asset_bytes)) {
            return reply(ServerResponse{200, gaze->content_type, std::move(*data), {}});
        }
    }
    reply(ServerResponse::not_found());
}
}
