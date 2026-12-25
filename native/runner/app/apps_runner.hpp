// Domain: remote-runner
#pragma once
// build / run / test processes of the registered apps (custos/src/apps/runner.ts). One process per
// (app, kind); output is delivered line by line; stopping one or its timeout kills the tree.
// The only place that starts or stops target-app processes.
#include "../adapters/process.hpp"
#include "../core/registry.hpp"
#include <boost/asio/steady_timer.hpp>

namespace odeum::runner {
class RunnerError : public std::runtime_error {
public:
    enum class Kind { busy, not_configured, start_failed };
    RunnerError(Kind kind, const std::string& message) : std::runtime_error(message), kind_(kind) {}
    Kind kind() const noexcept { return kind_; }
private:
    Kind kind_;
};

// "foo.exe" with cwd "build" -> "<runner dir>/build/foo.exe" (path.resolve): bare .exe/.bat/.cmd/.com
// names are looked up in the working directory, not on PATH. Paths and extension-less names are
// returned unchanged.
std::string resolve_bare_exe(const std::string& cmd, const std::string& cwd, const std::string& runner_dir, bool windows_paths);

// Splits process output into lines (\n or \r\n). An unterminated fragment waits for the next chunk;
// a fragment beyond 64 KiB is delivered as a line so a process cannot grow the buffer without bound.
class LineSplitter {
public:
    std::vector<std::string> push(std::string_view chunk);
private:
    std::string partial_;
};

// The deadline of one build / run / test. Builds and tests end by themselves, so one that does not is
// stopped after 30 minutes unless the registration sets its own limit; 0 there means no limit.
// A run has no limit of its own.
std::optional<std::chrono::seconds> time_limit(RunnerKind kind, const CmdConfig& cmd);

class AppsRunner {
public:
    using Launcher = std::function<std::shared_ptr<ChildProcess>(const ProcessSpec&, ChildProcess::Handlers)>;
    // op_id is the buildId / runId / testId the start answered, so a caller can tell its own operation apart.
    using LogListener = std::function<void(const std::string& app_id, RunnerKind, const std::string& op_id, const char* stream, const std::string& text)>;
    using ExitListener = std::function<void(const std::string& app_id, RunnerKind, const std::string& op_id, const ExitStatus&)>;

    AppsRunner(boost::asio::io_context& io, AppsRegistry& registry, Launcher launcher, std::function<std::string()> new_id);
    ~AppsRunner();
    bool is_active(const std::string& app_id, RunnerKind kind) const;
    std::optional<long long> run_pid(const std::string& app_id) const;
    // Throw RunnerError ("<kind> already running for <id>", "app <id> has no build command", spawn errors).
    std::string start_build(const AppConfig& app);
    std::string start_run(const AppConfig& app);
    std::string start_test(const AppConfig& app);
    // Kills the process tree of one kind. False when it is not running, or when `op_id` is given and names
    // another operation (the one the caller meant has already ended).
    bool stop(const std::string& app_id, RunnerKind kind, const std::optional<std::string>& op_id = std::nullopt);
    bool kill(const std::string& app_id) { return stop(app_id, RunnerKind::run); }
    void shutdown();
    void on_log(LogListener listener) { log_listeners_.push_back(std::move(listener)); }
    void on_exit(ExitListener listener) { exit_listeners_.push_back(std::move(listener)); }

private:
    struct Active {
        RunnerKind kind;
        std::string op_id;
        std::shared_ptr<ChildProcess> process;
        std::unique_ptr<boost::asio::steady_timer> timer;
        long long started_at = 0;
        bool killed = false, timed_out = false;
    };
    boost::asio::io_context& io_;
    AppsRegistry& registry_;
    Launcher launcher_;
    std::function<std::string()> new_id_;
    std::map<std::string, std::map<RunnerKind, std::shared_ptr<Active>>> active_;
    std::vector<LogListener> log_listeners_;
    std::vector<ExitListener> exit_listeners_;
    std::string start(const AppConfig& app, RunnerKind kind, const CmdConfig& cmd);
    void emit_log(const std::string& app_id, RunnerKind kind, const std::string& op_id, const char* stream, const std::string& line);
    // The state shown while other processes of the app are still active; `resting` when none is.
    Lifecycle lifecycle_of(const std::string& app_id, Lifecycle resting) const;
    std::optional<long long> shown_pid(const std::string& app_id) const;
    void exited(const std::string& app_id, const std::shared_ptr<Active>& active, const ExitStatus& status);
};
}
