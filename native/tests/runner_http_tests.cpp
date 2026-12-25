// Domain: remote-runner
// The assembled server over real sockets: custos/tests/farm-routes.test.ts, the playlog / settings /
// apps routes, the WebSocket broker (audience-broker.test.ts, control), static serving, and the
// boundary / security checks added by the port (body and header limits, Host / Origin).
#include "runner_check.hpp"
#include "test_process_id.hpp"
#include "runner_fake_http.hpp"
#include <csignal>
#include <adapters/clock.hpp>
#include <adapters/farm_store.hpp>
#include <adapters/playlog_files.hpp>
#include <app/api_router.hpp>
#include <app/http_server.hpp>
#include <app/settings.hpp>
#include <app/ws_broker.hpp>
#include <boost/beast/websocket.hpp>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace odeum::runner;
using namespace runner_test;
namespace beast = boost::beast;
namespace http = beast::http;
namespace fs = std::filesystem;

namespace {
// The clients below block in read(). A child's SIGCHLD may land on any thread and would end that read
// with EINTR, so only the runner's own thread takes the signal.
void take_child_signals(bool take) {
#ifndef _WIN32
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGCHLD);
    pthread_sigmask(take ? SIG_UNBLOCK : SIG_BLOCK, &set, nullptr);
#else
    static_cast<void>(take);
#endif
}

// Answers every offer with `next`; set before each request, read on the io thread while the request is served.
class FakeRtc : public RtcService {
public:
    RtcResult next = RtcError{};
    void create_session(const AppConfig&, std::string, std::function<void(RtcResult)> done) override { done(next); }
    bool close_session(const std::string&) override { return false; }
    void close_all_for_app(const std::string&) override {}
    Json diagnostics() const override { return Json::array(); }
    void shutdown() override {}
};

struct Options {
    AuthSettings auth;
    bool farm = false;
    bool loopback_policy = true;
    std::size_t droppable_queue_bytes = ServerLimits{}.ws_droppable_queue_bytes;
    std::string bridge_screenshot{};  // the demo app gets an in-app bridge that returns this
    RtcService* rtc = nullptr;
    std::string android_serial{};  // the demo app runs on this device
};

struct Runner {
    boost::asio::io_context io;
    fs::path dir;
    std::unique_ptr<FakeHttpServer> cernere, bridge;
    std::unique_ptr<AppsRegistry> registry;
    std::unique_ptr<AppsRunner> runner;
    std::unique_ptr<CernereAuth> auth;
    std::unique_ptr<MediaTools> media;
    std::unique_ptr<ScreenshotSource> screenshots;
    RuntimeStreamPrefs prefs;
    std::unique_ptr<ScreenshotStreamer> streamer;
    ControlLease control;
    std::unique_ptr<AudienceRoom> audience;
    std::unique_ptr<InputForwarder> input;
    std::unique_ptr<PlayLogRecorder> play_log;
    std::unique_ptr<IceServerProvider> ice;
    std::unique_ptr<UnityProxy> unity;
    std::unique_ptr<FarmRuntime> farm;
    std::unique_ptr<ApiRouter> router;
    std::unique_ptr<WsBroker> broker;
    std::unique_ptr<HttpServer> server;
    std::uint16_t port = 0, second_port = 0;
    std::thread thread;
    std::string farm_token = std::string(40, 'x');

    explicit Runner(Options o) {
        static int n = 0;
        dir = fs::temp_directory_path() / ("odeum-http-" + std::to_string(odeum_test::process_id()) + "-" + std::to_string(++n));
        fs::remove_all(dir);
        fs::create_directories(dir / "plays" / "demo");
        fs::create_directories(dir / "gaze" / "wasm");
        std::ofstream(dir / "plays" / "demo" / "20261011-000000-abcdef.jsonl", std::ios::binary) << "{\"seq\":0}\n";
        std::ofstream(dir / "gaze" / "NOTICE.txt") << "notice";
        std::ofstream(dir / "gaze" / "secret.txt") << "secret";
        if (o.farm) {
            cernere = std::make_unique<FakeHttpServer>(io, [](const FakeHttpServer::Request& r) {
                const auto auth = std::string(r[http::field::authorization]);
                if (auth == "Bearer alice" || auth == "Bearer bob") return FakeResponse{200, R"({"user":{"id":")" + auth.substr(7) + R"("}})", {}, {}};
                return FakeResponse{401, "{}", {}, {}};
            });
            o.auth.cernere_url = "http://127.0.0.1:" + std::to_string(cernere->port());
        }
        auto apps = parse_apps_config(Json::parse(R"({"apps":[{"id":"demo","name":"Demo","run":{"cwd":".","cmd":"sh","args":["-c","echo hi"]},
            "build":{"cwd":".","cmd":"sh","args":["-c","sleep 5"]},"input":{"buttons":[{"label":"Big Jump","key":"Space"},{"label":"Quit","action":"kill"}]},"playLog":{}}]})"));
        if (!o.bridge_screenshot.empty()) {
            bridge = std::make_unique<FakeHttpServer>(io, [png = o.bridge_screenshot](const FakeHttpServer::Request&) { return FakeResponse{200, png, {}, {}}; });
            auto config = to_json(apps.apps.at(0));
            config["inAppBridge"] = Json{{"kind", "ergo"}, {"port", bridge->port()}};
            apps = parse_apps_config(Json{{"apps", Json::array({config})}});
        }
        if (!o.android_serial.empty()) {
            auto config = to_json(apps.apps.at(0));
            config["capture"] = Json{{"type", "android"}, {"androidSerial", o.android_serial}};
            apps = parse_apps_config(Json{{"apps", Json::array({config})}});
        }
        registry = std::make_unique<AppsRegistry>(apps.apps, epoch_ms);
        runner = std::make_unique<AppsRunner>(io, *registry, [this](const ProcessSpec& s, ChildProcess::Handlers h) { return ChildProcess::spawn(io, s, std::move(h)); }, random_uuid);
        auth = std::make_unique<CernereAuth>(io, o.auth, epoch_ms);
        media = std::make_unique<MediaTools>(io, "ffmpeg-missing-for-tests", CaptureHost{Platform::linux_os, ":0", ""}, "x264");
        screenshots = make_screenshot_source(io, *media);
        streamer = std::make_unique<ScreenshotStreamer>(io, *screenshots, prefs, std::nullopt, epoch_ms);
        audience = std::make_unique<AudienceRoom>(epoch_ms, random_uuid);
        input = std::make_unique<InputForwarder>(io, make_desktop_input(), "adb");
        play_log = std::make_unique<PlayLogRecorder>(io, PlayLogDeps{(dir / "plays").string(), [this](const std::string& id) { return registry->config(id); },
            [](const std::string& u) { return hash_player("salt", u); }, epoch_ms, [](const std::string& p) { return open_play_log_file(p); }, random_below,
            [this](const BridgeEndpoint& ep, auto done) { bridge_fetch_state(io, ep, std::move(done)); }});
        ice = std::make_unique<IceServerProvider>(io, std::nullopt, "", "", epoch_ms);
        unity = std::make_unique<UnityProxy>(*registry, control, [this](const BridgeTarget& t) { return std::make_shared<UnityBridgeClient>(io, BridgeEndpoint{t.host, t.port}); });
        if (o.farm) {
            std::ofstream(dir / "state.json") << R"({"version":1,"devices":{}})";
            farm = std::make_unique<FarmRuntime>();
            auto config = parse_farm_config(Json::parse(R"({"version":1,"hosts":[{"id":"host","tokenEnv":"HOST_TOKEN"}],
                "devices":[{"id":"pixel","hostId":"host","platform":"android","serial":"a","model":"Pixel","osVersion":"16"}]})"));
            farm->host_auth = std::make_unique<FarmHostAuth>(config.hosts, [this](const char*) { return std::optional<std::string>(farm_token); });
            farm->store = std::make_unique<FileFarmStore>((dir / "state.json").string());
            farm->pool = std::make_unique<DevicePool>(std::move(config), *farm->store, epoch_ms, random_uuid);
        }
        router = std::make_unique<ApiRouter>(RouterDeps{*registry, *runner, control, prefs, *auth, *unity, *media, *screenshots, *ice, o.rtc, farm.get(),
            (dir / "plays").string(), (dir / "gaze").string(), false, "1.2.3"});
        broker = std::make_unique<WsBroker>(WsBrokerDeps{*registry, *runner, *streamer, play_log.get(), control, *audience, *input, *auth, epoch_ms, random_uuid});
        WebAccessPolicy access{o.loopback_policy, {}, {}, "127.0.0.1"};
        ServerLimits limits;
        limits.ws_messages_per_second = 50;
        limits.ws_droppable_queue_bytes = o.droppable_queue_bytes;
        server = std::make_unique<HttpServer>(io, *router, *broker, access, limits);
        port = server->listen("127.0.0.1", 0, "backend");
        second_port = server->listen("127.0.0.1", 0, "frontend");
        take_child_signals(false);
        thread = std::thread([this] { take_child_signals(true); io.run(); });
    }
    ~Runner() {
        boost::asio::post(io, [this] { server->stop(); play_log->shutdown(); runner->shutdown(); streamer->shutdown(); io.stop(); });
        thread.join();
        fs::remove_all(dir);
    }
};

struct Reply {
    unsigned status;
    std::string body;
    std::map<std::string, std::string> headers;
    std::string header(const std::string& name) const { auto it = headers.find(name); return it == headers.end() ? std::string() : it->second; }
};

Reply request(std::uint16_t port, const std::string& method, const std::string& target, const std::string& body = {},
    std::vector<std::pair<std::string, std::string>> headers = {}) {
    boost::asio::io_context io;
    beast::tcp_stream stream(io);
    stream.connect({boost::asio::ip::make_address("127.0.0.1"), port});
    http::request<http::string_body> req(http::string_to_verb(method), target, 11);
    req.set(http::field::host, "127.0.0.1:" + std::to_string(port));
    for (const auto& [k, v] : headers) req.set(k, v);
    if (!body.empty() || method == "POST" || method == "PUT") { req.body() = body; req.prepare_payload(); }
    http::write(stream, req);
    beast::flat_buffer buffer;
    http::response_parser<http::string_body> parser;
    parser.body_limit(64 * 1024 * 1024);
    beast::error_code error;
    http::read(stream, buffer, parser, error);
    if (error && !parser.is_done()) throw std::runtime_error("Incomplete HTTP reply: "
        + std::string(error.category().name()) + "/" + std::to_string(error.value()));
    Reply out{parser.get().result_int(), parser.get().body(), {}};
    for (const auto& f : parser.get()) {
        std::string name(f.name_string());
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        out.headers[name] = std::string(f.value());
    }
    return out;
}

Json json(const Reply& r) { return Json::parse(r.body); }

struct WsClient {
    boost::asio::io_context io;
    beast::websocket::stream<beast::tcp_stream> ws{io};
    WsClient(std::uint16_t port, const std::string& target = "/ws", const std::string& origin = {}) {
        beast::get_lowest_layer(ws).connect({boost::asio::ip::make_address("127.0.0.1"), port});
        ws.set_option(beast::websocket::stream_base::decorator([origin](beast::websocket::request_type& r) { if (!origin.empty()) r.set(http::field::origin, origin); }));
        ws.handshake("127.0.0.1:" + std::to_string(port), target);
        beast::get_lowest_layer(ws).expires_never();
    }
    void send(const std::string& text) { ws.text(true); ws.write(boost::asio::buffer(text)); }
    // Next message, the close code as {"closed": code}, or {"timeout": true} (sync reads cannot time out).
    Json next(std::chrono::milliseconds timeout = std::chrono::milliseconds(5000)) {
        beast::flat_buffer buffer;
        std::optional<beast::error_code> result;
        ws.async_read(buffer, [&](beast::error_code e, std::size_t) { result = e; });
        io.restart();
        io.run_for(timeout);
        if (!result) {
            beast::get_lowest_layer(ws).cancel();
            io.restart();
            io.run_for(std::chrono::milliseconds(500));
            return Json{{"timeout", true}};
        }
        if (*result) return Json{{"closed", ws.reason().code}};
        return Json::parse(beast::buffers_to_string(buffer.data()));
    }
    Json until(const std::string& type) {
        for (int i = 0; i < 50; ++i) { auto m = next(); if (m.contains("closed") || m.contains("timeout") || m["type"] == type) return m; }
        return Json{{"missing", type}};
    }
};
}

int main(int argc, char** argv) {
    return run_all(argc, argv, "runner.http", {
        {"app > /api/health on both ports, no-store headers, unknown paths 404", [] {
            Runner r({});
            for (auto port : {r.port, r.second_port}) {
                const auto health = request(port, "GET", "/api/health");
                check(health.status == 200 && health.body == R"({"ok":true,"status":"ok","service":"odeum-runner","version":"1.2.3","apps":1})", "health " + health.body);
                check(health.header("cache-control") == "no-store, no-cache, must-revalidate" && health.header("pragma") == "no-cache", "cache headers");
            }
            const auto missing = request(r.port, "GET", "/nope");
            check(missing.status == 404 && missing.body == "404 Not Found", "404");
            check(request(r.port, "GET", "/api/apps/demo/build").status == 404, "wrong method falls through to 404");
        }},
        {"static > embedded UI, gaze asset allowlist, no traversal", [] {
            Runner r({});
            const auto index = request(r.port, "GET", "/");
            check(index.status == 200 && index.header("content-type") == "text/html; charset=utf-8" && index.body.find("<html") != std::string::npos, "index");
            check(request(r.port, "GET", "/index.html").body == index.body, "index.html");
            check(request(r.port, "GET", "/js/app.js").header("content-type") == "text/javascript; charset=utf-8", "js");
            check(request(r.port, "GET", "/gaze-assets/NOTICE.txt").body == "notice", "allowlisted gaze file");
            check(request(r.port, "GET", "/gaze-assets/secret.txt").status == 404, "other files unreachable");
            check(request(r.port, "GET", "/gaze-assets/../gaze/NOTICE.txt").status == 404 && request(r.port, "GET", "/gaze-assets/%2e%2e/secret.txt").status == 404, "traversal");
            check(request(r.port, "GET", "/gaze-assets/vision_bundle.mjs").status == 404, "allowlisted but absent");
            check(request(r.port, "POST", "/js/app.js").status == 404, "static is GET only");
        }},
        {"apps-routes > list, detail, status, build/run conflicts, kill and unknown apps", [] {
            Runner r({});
            const auto list = json(request(r.port, "GET", "/api/apps"));
            check(list["apps"].size() == 1 && list["apps"][0]["config"]["id"] == "demo" && !list["apps"][0]["config"].contains("run"), "redacted list");
            check(json(request(r.port, "GET", "/api/apps/demo"))["status"]["lifecycle"] == "idle", "detail");
            check(request(r.port, "GET", "/api/apps/nope/status").body == R"({"ok":false,"error":"unknown_app","detail":"no app is registered as nope"})", "unknown");
            const auto build = json(request(r.port, "POST", "/api/apps/demo/build"));
            check(build["ok"] == true && build["buildId"].is_string(), "build started");
            const auto again = request(r.port, "POST", "/api/apps/demo/build");
            check(again.status == 409 && json(again)["error"] == "app_busy" && json(again)["detail"] == "build already running for demo", "409");
            check(request(r.port, "POST", "/api/apps/demo/test").status == 409 && json(request(r.port, "POST", "/api/apps/demo/test"))["error"] == "not_configured", "no test");
            check(json(request(r.port, "POST", "/api/apps/demo/kill"))["ok"] == false, "no run to kill");
            check(request(r.port, "POST", "/api/apps/nope/build/cancel").status == 404 && request(r.port, "POST", "/api/apps/demo/build/cancel", R"({"opId":1})").status == 400, "cancel validation");
            check(json(request(r.port, "POST", "/api/apps/demo/test/cancel"))["ok"] == false, "no test to cancel");
            check(json(request(r.port, "POST", "/api/apps/demo/build/cancel", R"({"opId":"earlier"})"))["ok"] == false, "another build");
            check(json(request(r.port, "POST", "/api/apps/demo/build/cancel", Json{{"opId", build["buildId"]}}.dump()))["ok"] == true, "build cancelled");
            check(request(r.port, "POST", "/api/apps/demo/screenshot").status == 409, "no capture config");
            check(request(r.port, "POST", "/api/apps/demo/rtc/offer", R"({"sdp":"v=0"})").status == 409, "offer needs capture or bridge");
            check(request(r.port, "POST", "/api/apps/_/rtc/close", R"({})").body == R"({"ok":false,"error":"invalid_request","detail":"sessionId must be a non-empty string"})", "close validation");
            const auto broken = request(r.port, "POST", "/api/apps/_/rtc/close", "nope");
            check(broken.status == 400 && json(broken)["error"] == "invalid_json", "a broken body is the caller's mistake");
            check(json(request(r.port, "GET", "/api/apps/_/rtc/ice-servers"))["iceServers"][0]["urls"][0] == "stun:stun.cloudflare.com:3478", "ice servers");
            check(json(request(r.port, "GET", "/api/apps/_/rtc/diagnostic"))["sessions"].is_array(), "diagnostic");
        }},
        {"rtc-routes > every failure has its own status and word", [] {
            FakeRtc rtc;
            Options options;
            options.bridge_screenshot = "not a png";
            options.rtc = &rtc;
            Runner r(options);
            auto offer = [&](const std::string& body) { return request(r.port, "POST", "/api/apps/demo/rtc/offer", body); };
            auto expect = [&](const auto& got, unsigned status, const std::string& code) {
                check(got.status == status && json(got)["ok"] == false && json(got)["error"] == code, code + " " + std::to_string(got.status) + " " + got.body);
            };
            expect(offer("{"), 400, "invalid_json");
            expect(offer("{}"), 400, "sdp_required");
            rtc.next = RtcError{RtcError::Kind::invalid_offer, "invalid SDP offer"};
            expect(offer(R"({"sdp":"v=0"})"), 400, "invalid_request");
            rtc.next = RtcError{RtcError::Kind::limit_exceeded, "too many WebRTC sessions (32)"};
            expect(offer(R"({"sdp":"v=0"})"), 503, "limit_exceeded");
            rtc.next = RtcError{RtcError::Kind::media_failed, "ffmpeg is missing"};
            expect(offer(R"({"sdp":"v=0"})"), 502, "media_failed");
            rtc.next = RtcAnswer{"s1", "v=0", "answer", std::nullopt};
            check(json(offer(R"({"sdp":"v=0"})"))["sessionId"] == "s1", "answered");
            expect(request(r.port, "POST", "/api/apps/demo/screenshot"), 502, "capture_failed");
        }},
        {"settings-routes > GET / PUT with validation", [] {
            Runner r({});
            check(request(r.port, "GET", "/api/settings/stream").body == R"({"ok":true,"prefs":{}})", "empty");
            check(request(r.port, "PUT", "/api/settings/stream", R"({"maxWidth":640,"intervalSec":2})").body == R"({"ok":true,"prefs":{"intervalSec":2,"maxWidth":640}})", "set");
            check(request(r.port, "PUT", "/api/settings/stream", "nope").body == R"({"ok":false,"error":"invalid_json","detail":"the request body is not valid JSON"})", "invalid JSON");
            check(json(request(r.port, "PUT", "/api/settings/stream", "3"))["error"] == "invalid_request", "not an object");
            check(request(r.port, "PUT", "/api/settings/stream", R"({"intervalSec":61})").status == 400, "range");
            check(request(r.port, "PUT", "/api/settings/stream", R"({"intervalSec":null})").body == R"({"ok":true,"prefs":{"maxWidth":640}})", "clear");
        }},
        {"playlog-routes > serves the list and NDJSON bodies", [] {
            Runner r({});
            const auto list = json(request(r.port, "GET", "/api/playlogs?appId=demo"));
            check(list["logs"].size() == 1 && list["logs"][0]["run"] == "20261011-000000-abcdef", "list");
            const auto body = request(r.port, "GET", "/api/playlogs/demo/20261011-000000-abcdef");
            check(body.header("content-type") == "application/x-ndjson; charset=utf-8" && body.body == "{\"seq\":0}\n", "body");
            check(request(r.port, "GET", "/api/playlogs/demo/nope").status == 404 && request(r.port, "GET", "/api/playlogs/demo/..%2f..%2fsecret").status == 404, "invalid ids");
        }},
        {"auth > token-required mode protects every API prefix, not health or the UI", [] {
            Runner r({AuthSettings{false, "", true}});
            for (const auto* path : {"/api/apps", "/api/apps/demo", "/api/apps/x/unknown", "/api/settings/stream", "/api/video/encoder", "/api/unity/demo/status", "/api/playlogs", "/api/playlogs/demo/x"}) {
                check(request(r.port, "GET", path).body == R"({"ok":false,"error":"unauthorized"})", std::string("401 for ") + path);
            }
            check(request(r.port, "GET", "/api/apps", {}, {{"authorization", "Bearer t"}}).status == 200, "token accepted");
            check(request(r.port, "GET", "/api/health").status == 200 && request(r.port, "GET", "/").status == 200, "open paths");
            WsClient anonymous(r.port);
            check(anonymous.next()["closed"] == 4401, "ws without token closes with 4401");
            WsClient with_token(r.port, "/ws?token=t");
            check(with_token.next()["type"] == "welcome", "ws with token");
        }},
        {"boundary > request body 256 KiB accepted, + 1 is 413; headers beyond 16 KiB are 431", [] {
            Runner r({});
            std::string at_limit = R"({"intervalSec":1,"pad":")" + std::string(256 * 1024 - 26, 'a') + "\"}";
            check(at_limit.size() == 256 * 1024, "fixture size");
            check(request(r.port, "PUT", "/api/settings/stream", at_limit).status == 200, "exactly 256 KiB");
            const auto over = request(r.port, "PUT", "/api/settings/stream", at_limit + " ");
            check(over.status == 413 && over.body == "Payload Too Large", "limit + 1");
            check(request(r.port, "GET", "/api/health", {}, {{"x-filler", std::string(17 * 1024, 'h')}}).status == 431, "header limit");
            std::string deep(40, '[');
            check(request(r.port, "PUT", "/api/settings/stream", deep + std::string(40, ']')).status == 400, "nesting beyond the budget is rejected");
        }},
        {"security > cross-origin writes and WebSockets refused; foreign Host refused on loopback", [] {
            Runner r({});
            const auto origin = "http://127.0.0.1:" + std::to_string(r.port);
            check(request(r.port, "POST", "/api/apps/demo/kill", "", {{"origin", "http://evil.test"}}).status == 403, "cross-origin POST");
            check(request(r.port, "POST", "/api/apps/demo/kill", "", {{"origin", origin}}).status == 200, "same-origin POST");
            check(request(r.port, "GET", "/api/apps", "", {{"origin", "http://evil.test"}}).status == 200, "cross-origin reads still answer (CORS blocks reading)");
            check(request(r.port, "GET", "/api/health", "", {{"host", "evil.test"}}).status == 403, "DNS rebinding Host");
            bool refused = false;
            try { WsClient foreign(r.port, "/ws", "http://evil.test"); } catch (const std::exception&) { refused = true; }
            check(refused, "cross-origin WebSocket refused at the handshake");
            WsClient same(r.port, "/ws", origin);
            check(same.next()["type"] == "welcome", "same-origin WebSocket");
        }},
        {"ws > subscribe, status / log / exit fan-out, input gating and message checks", [] {
            Runner r({});
            WsClient player(r.port), spectator(r.port);
            const auto welcome = player.next();
            check(welcome["type"] == "welcome" && welcome["clientId"].get<std::string>().size() == 36, "welcome");
            spectator.next();
            player.send(R"({"type":"subscribe","appId":"demo"})");
            check(player.next()["type"] == "audience-history" && player.next()["type"] == "hello", "history then hello");
            check(player.next() == Json{{"type", "control"}, {"appId", "demo"}, {"role", "free"}}, "free");
            spectator.send(R"({"type":"subscribe","appId":"demo"})");
            spectator.until("control");
            player.send(R"({"type":"key","appId":"demo","key":"W","down":true})");
            check(player.until("control")["role"] == "player", "first input takes the lease");
            check(spectator.until("control")["role"] == "spectator", "others become spectators");
            spectator.send(R"({"type":"control","appId":"demo","want":true})");
            check(spectator.until("control")["role"] == "spectator", "lease is not stolen");
            const auto run_id = json(request(r.port, "POST", "/api/apps/demo/run", "", {{"x-custos-client", welcome["clientId"].get<std::string>()}}))["runId"];
            const auto log_line = player.until("log");
            check(log_line.value("text", "") == "hi" && log_line["opId"] == run_id, "log line: " + log_line.dump());
            const auto exit = player.until("exit");
            check(exit["exitCode"] == 0 && exit["opId"] == run_id, "exit: " + exit.dump());
            player.send("not json");
            check(player.until("error")["message"] == "invalid JSON", "invalid JSON");
            player.send(R"({"type":"subscribe","appId":"nope"})");
            check(player.until("error")["message"] == "unknown appId: nope", "unknown app");
            player.send(R"({"type":"button","appId":"demo","id":"quit"})");
            check(player.until("error")["message"] == "use POST /api/apps/:id/kill for kill button", "kill button");
            player.send(R"({"type":"button","appId":"demo","id":"nope"})");
            check(player.until("error")["message"] == "unknown button: nope", "unknown button");
            player.send(R"({"type":"pointer","appId":"demo","x":2,"y":0,"button":"left","phase":"down"})");
            check(player.until("error")["message"] == "invalid pointer message", "pointer range");
            spectator.send(R"({"type":"comment","appId":"demo","text":"  nice\n run "})");
            const auto comment = player.until("comment");
            check(comment["text"] == "nice run", "comment normalised and fanned out");
            spectator.send(R"({"type":"comment","appId":"demo","text":"   "})");
            check(spectator.until("error")["message"] == "comment must be 1-200 characters", "empty comment");
        }},
        {"audience-broker > fans out to player, spectator and log window, isolates apps, rejects bursts", [] {
            Runner r({});
            WsClient player(r.port), spectator(r.port), log_window(r.port);
            for (auto* c : {&player, &spectator, &log_window}) c->next();
            player.send(R"({"type":"subscribe","appId":"demo"})");
            player.until("control");
            spectator.send(R"({"type":"subscribe","appId":"demo"})");
            spectator.until("control");
            log_window.send(R"({"type":"audience-subscribe","appId":"demo"})");
            check(log_window.until("audience-history")["events"].empty(), "empty history");
            spectator.send(R"({"type":"audience-send","appId":"demo","kind":"stamp","stamp":"heart"})");
            const auto a = player.until("audience-event"), b = spectator.until("audience-event"), c = log_window.until("audience-event");
            check(a["event"]["stamp"] == "heart" && a == b && b == c, "same event to all three");
            check(a["event"]["sender"].get<std::string>().rfind("観戦者 ", 0) == 0, "anonymous sender name");
            spectator.send(R"({"type":"audience-send","appId":"demo","kind":"message","text":"burst"})");
            check(spectator.until("error")["message"] == "少し待ってから送信してください。", "750 ms burst limit");
            spectator.send(R"({"type":"audience-send","appId":"other","kind":"message","text":"x"})");
            check(spectator.until("error")["message"] == "invalid audience message or subscription", "not joined");
            spectator.send(R"({"type":"audience-send","appId":"demo","kind":"stamp","stamp":"forged"})");
            check(spectator.until("error")["message"] == "invalid audience message or subscription", "forged stamp");
            log_window.send(R"({"type":"audience-subscribe","appId":"nope"})");
            check(log_window.until("error")["message"] == "unknown audience app", "unknown app");
            WsClient replay(r.port);
            replay.next();
            replay.send(R"({"type":"audience-subscribe","appId":"demo"})");
            check(replay.until("audience-history")["events"].size() == 1, "history replayed");
        }},
        {"ws > a screenshot larger than the droppable queue limit is still sent when nothing is queued", [] {
            Options o;
            o.droppable_queue_bytes = 1000;
            o.bridge_screenshot = std::string("\x89PNG\r\n\x1a\n", 8) + std::string(5000, 'x');
            Runner r(o);
            WsClient viewer(r.port);
            viewer.next();
            viewer.send(R"({"type":"subscribe","appId":"demo"})");
            const auto frame = viewer.until("screenshot");
            check(frame.value("type", "") == "screenshot" && frame["png_b64"].get<std::string>().size() > 5000, "large frame delivered: " + frame.dump().substr(0, 200));
        }},
        {"settings > defaults, required pairs and the runner's own asset locations", [] {
            auto load = [](std::map<std::string, std::string> values) {
                return load_settings([values](const char* name) { auto it = values.find(name); return it == values.end() ? std::nullopt : std::optional<std::string>(it->second); }, "/work");
            };
            const auto s = load({});
            check(s.backend_port == 7676 && s.frontend_port == 4649 && s.host == "127.0.0.1" && s.apps_file == "/work/config/apps.json" && s.playlog_dir == "/work/logs/plays", "defaults");
            check(s.gaze_assets_dir == "/work/native/runner/web/gaze-assets" && s.process_loopback_source == "/work/native/runner/process_loopback/ProcessLoopback.cs", "asset locations in this repository");
            check(s.service_version == "unknown" && load({{"EXCUBITOR_SERVICE_VERSION", "4.5.6"}}).service_version == "4.5.6" && load({{"EXCUBITOR_SERVICE_VERSION", ""}}).service_version == "unknown", "the version Excubitor started this process as");
            throws([&] { load({{"CUSTOS_TURN_KEY_ID", "id"}}); }, "TURN key id without a token");
            throws([&] { load({{"CUSTOS_TURN_KEY_API_TOKEN", "token"}}); }, "TURN token without a key id");
            check(load({{"CUSTOS_TURN_KEY_ID", " id "}, {"CUSTOS_TURN_KEY_API_TOKEN", "token"}}).turn_key_id == "id", "both");
            throws([&] { load({{"CUSTOS_PORT", "http"}}); }, "port");
        }},
        {"boundary > WebSocket message size and rate limits close the connection", [] {
            Runner r({});
            WsClient big(r.port);
            big.next();
            big.send(R"({"type":"comment","pad":")" + std::string(64 * 1024, 'x') + "\"}");
            check(big.next().contains("closed"), "message beyond 64 KiB closes");
            WsClient flood(r.port);
            flood.next();
            for (int i = 0; i < 60; ++i) flood.send(R"({"type":"unsubscribe","appId":"demo"})");
            check(flood.next()["closed"] == 1008, "rate limit closes with 1008");
        }},
        {"farm-routes > both exact device-list path and lease subpaths require user authentication", [] {
            Runner r({AuthSettings{false, "", false}, true});
            check(request(r.port, "GET", "/api/farm/devices").status == 401, "list needs auth");
            check(request(r.port, "GET", "/api/farm/devices", {}, {{"authorization", "Bearer alice"}}).status == 200, "user");
            check(request(r.port, "POST", "/api/farm/devices/pixel/lease", R"({"ttlSec":60})").status == 401, "lease needs auth");
        }},
        {"farm-routes > host credentials cannot be used as user credentials and vice versa; no impersonation", [] {
            Runner r({AuthSettings{false, "", false}, true});
            const std::string report = R"({"devices":[{"id":"pixel","connected":true,"readyGeneration":1}]})";
            check(request(r.port, "POST", "/api/farm/hosts/host/report", report, {{"authorization", "Bearer alice"}}).status == 401, "user as host");
            check(request(r.port, "POST", "/api/farm/hosts/other/report", report, {{"authorization", "Bearer " + r.farm_token}}).status == 401, "other host");
            check(request(r.port, "POST", "/api/farm/hosts/host/report", report, {{"authorization", "Bearer " + r.farm_token}}).status == 200, "host");
            check(request(r.port, "POST", "/api/farm/devices/pixel/lease", R"({"ttlSec":60})", {{"authorization", "Bearer " + r.farm_token}}).status == 401, "host as user");
            check(request(r.port, "POST", "/api/farm/devices/pixel/lease", R"({"ttlSec":60,"ownerId":"bob"})", {{"authorization", "Bearer alice"}}).status == 400, "owner impersonation");
            const auto acquired = request(r.port, "POST", "/api/farm/devices/pixel/lease", R"({"ttlSec":60})", {{"authorization", "Bearer alice"}});
            check(acquired.status == 201, "acquired");
            const auto lease = json(acquired)["lease"]["id"].get<std::string>();
            check(request(r.port, "POST", "/api/farm/devices/pixel/lease", R"({"ttlSec":60})", {{"authorization", "Bearer bob"}}).status == 409, "taken");
            check(request(r.port, "POST", "/api/farm/devices/pixel/lease/release", R"({"leaseId":")" + lease + "\"}", {{"authorization", "Bearer bob"}}).status == 403, "not the owner");
            const auto released = request(r.port, "POST", "/api/farm/devices/pixel/lease/release", R"({"leaseId":")" + lease + "\"}", {{"authorization", "Bearer alice"}});
            check(json(released)["availability"] == "cleanup", "released");
        }},
        {"control > only the player builds, runs, tests and stops while somebody plays", [] {
            Runner r({});
            WsClient player(r.port);
            const auto id = player.next()["clientId"].get<std::string>();
            player.send(R"({"type":"subscribe","appId":"demo"})");
            player.until("control");
            player.send(R"({"type":"control","appId":"demo","want":true})");
            check(player.until("control")["role"] == "player", "holds the app");
            for (const auto* path : {"build", "run", "test", "kill", "build/cancel", "test/cancel"}) {
                for (const auto& headers : {std::vector<std::pair<std::string, std::string>>{}, {{"x-custos-client", "somebody-else"}}}) {
                    const auto refused = request(r.port, "POST", std::string("/api/apps/demo/") + path, {}, headers);
                    check(refused.status == 409 && json(refused)["error"] == "spectating", std::string("refused ") + path + " " + refused.body);
                }
            }
            check(request(r.port, "POST", "/api/apps/demo/build", {}, {{"x-custos-client", id}}).status == 200, "the player builds");
            check(json(request(r.port, "POST", "/api/apps/demo/build/cancel", {}, {{"x-custos-client", id}}))["ok"] == true, "the player cancels");
            player.send(R"({"type":"control","appId":"demo","want":false})");
            check(player.until("control")["role"] == "free", "given back");
            check(request(r.port, "POST", "/api/apps/demo/kill").status == 200, "free again");
        }},
        {"farm > an app on a farm device runs only for the holder of its lease", [] {
            Options o{AuthSettings{false, "", true}, true};
            o.android_serial = "a";
            Runner r(o);
            const std::vector<std::pair<std::string, std::string>> alice{{"authorization", "Bearer alice"}}, bob{{"authorization", "Bearer bob"}};
            auto post = [&](const std::string& path, const std::string& body, const auto& who) { return request(r.port, "POST", path, body, who); };
            auto refused = [&](const auto& got, unsigned status, const std::string& code) { check(got.status == status && json(got)["error"] == code, code + " " + got.body); };
            check(post("/api/apps/demo/build", "", bob).status == 200, "a build does not touch the device");
            refused(post("/api/apps/demo/run", "", alice), 409, "lease_required");
            refused(post("/api/apps/demo/run", R"({"leaseId":"00000000-0000-4000-8000-000000000000"})", alice), 409, "stale_lease");
            const auto report = json(post("/api/farm/hosts/host/report", R"({"devices":[{"id":"pixel","connected":true}]})", std::vector<std::pair<std::string, std::string>>{{"authorization", "Bearer " + r.farm_token}}));
            post("/api/farm/hosts/host/report", Json{{"devices", {{{"id", "pixel"}, {"connected", true}, {"readyGeneration", report["devices"][0]["generation"]}}}}}.dump(),
                std::vector<std::pair<std::string, std::string>>{{"authorization", "Bearer " + r.farm_token}});
            const auto lease = json(post("/api/farm/devices/pixel/lease", R"({"ttlSec":60})", alice));
            const auto body = Json{{"leaseId", lease["lease"]["id"]}}.dump();
            refused(post("/api/apps/demo/run", body, bob), 403, "lease_owner_mismatch");
            refused(post("/api/apps/demo/kill", "", bob), 409, "device_unavailable");
            check(post("/api/apps/demo/run", body, alice).status == 200, "alice runs");
            check(post("/api/apps/demo/kill", "", alice).status == 200, "alice stops");
            post("/api/farm/devices/pixel/lease/release", body, alice);
            refused(post("/api/apps/demo/run", body, alice), 409, "stale_lease");
            check(post("/api/apps/demo/kill", "", bob).status == 200, "what is left on a returned device can be stopped");
        }},
        {"farm-routes > bad client JSON is 400; corrupt persisted JSON is 503 without exposing its contents; pending write is 503", [] {
            Runner r({AuthSettings{false, "", false}, true});
            check(request(r.port, "POST", "/api/farm/devices/pixel/lease", "{", {{"authorization", "Bearer alice"}}).status == 400, "bad JSON");
            request(r.port, "POST", "/api/farm/hosts/host/report", R"({"devices":[{"id":"pixel","connected":true,"readyGeneration":1}]})", {{"authorization", "Bearer " + r.farm_token}});
            std::ofstream(r.dir / "state.json.pending") << "unresolved-write";
            check(request(r.port, "POST", "/api/farm/devices/pixel/lease", R"({"ttlSec":60})", {{"authorization", "Bearer alice"}}).status == 503, "uncommitted acquisition");
            fs::remove(r.dir / "state.json.pending");
            std::ofstream(r.dir / "state.json") << "private-corrupt-state";
            const auto failure = request(r.port, "GET", "/api/farm/devices", {}, {{"authorization", "Bearer alice"}});
            check(failure.status == 503 && failure.body == R"({"ok":false,"error":"farm_storage_unavailable"})", "corrupt state hidden");
        }},
    });
}
