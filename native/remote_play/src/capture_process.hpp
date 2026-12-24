// Domain: remote-runner
#pragma once
// The ffmpeg child of one capture: started in a kill-on-close job (its
// children end with it), output read line by line, the exit reported once.
// Windows only; elsewhere start() refuses.
#include "odeum/remote_play/target.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace odeum::remote_play {

class CaptureProcess {
public:
    using LineFn = std::function<void(std::string_view line)>;
    /// Called on the waiter thread; it must not destroy the CaptureProcess.
    using ExitFn = std::function<void(int exit_code)>;

    virtual ~CaptureProcess() = default;   ///< terminates and joins its threads
    virtual void terminate() = 0;           ///< safe from any thread, more than once

    static std::unique_ptr<CaptureProcess> start(const std::string& program, const CaptureTarget& target,
                                                 int port, LineFn on_line, ExitFn on_exit,
                                                 std::string& err);
};

/// CommandLineToArgvW quoting of one argument (pure, every system).
std::string quote_windows_arg(const std::string& arg);

} // namespace odeum::remote_play
