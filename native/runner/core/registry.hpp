// Domain: remote-runner
#pragma once
// In-memory app registry: the loaded configuration and each app's lifecycle status, the single
// source of truth for API and WebSocket answers. Port of custos/src/apps/registry.ts.
#include "app_config.hpp"
#include <functional>
#include <map>
#include <utility>

namespace odeum::runner {
enum class RunnerKind { build, run, test };
const char* to_string(RunnerKind kind);

// idle | building | built | running | stopped | crashed | killed | testing
enum class Lifecycle { idle, building, built, running, stopped, crashed, killed, testing };
const char* to_string(Lifecycle lifecycle);

// How one build / run / test ended. `running` until its process has exited.
enum class OpState { running, succeeded, failed, cancelled, timed_out };
const char* to_string(OpState state);

// The latest build, run or test of an app. `id` is the buildId / runId / testId the start answered.
struct OpResult {
    std::string id;
    OpState state = OpState::running;
    std::optional<int> exit_code;
    std::optional<std::string> signal;
    long long started_at = 0;  // epoch ms
    std::optional<long long> finished_at;
};

struct AppStatus {
    std::string id;
    // One word for the page. While several processes are active it names the most important one
    // (run, then test, then build); `ops` tells them apart.
    Lifecycle lifecycle = Lifecycle::idle;
    std::optional<long long> pid;
    std::optional<int> last_exit_code;
    long long last_change_at = 0;  // epoch ms
    std::optional<std::string> last_build_id, last_run_id, last_test_id;
    std::map<RunnerKind, OpResult> ops;
};
Json to_json(const AppStatus& status);

struct StatusPatch {
    std::optional<std::optional<long long>> pid;
    std::optional<std::optional<int>> last_exit_code;
    std::optional<std::optional<std::string>> last_build_id, last_run_id, last_test_id;
    std::optional<std::pair<RunnerKind, OpResult>> op;
};

class AppsRegistry {
public:
    using Listener = std::function<void(const std::string& app_id, const AppStatus& status)>;
    AppsRegistry(std::vector<AppConfig> apps, std::function<long long()> now_ms);
    const std::vector<AppConfig>& configs() const { return apps_; }
    const AppConfig* config(const std::string& id) const;
    const AppStatus* status(const std::string& id) const;
    // False for an unknown app id. Notifies every listener with the merged status.
    bool set_lifecycle(const std::string& id, Lifecycle next, const StatusPatch& patch = {});
    long long now() const { return now_(); }
    void on_status_changed(Listener listener) { listeners_.push_back(std::move(listener)); }
private:
    std::vector<AppConfig> apps_;
    std::map<std::string, AppStatus> status_;
    std::function<long long()> now_;
    std::vector<Listener> listeners_;
};
}
