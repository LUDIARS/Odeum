// Domain: remote-runner
#pragma once
// Environment variables, command-line arguments and console output as UTF-8 on every platform.
// Windows' narrow APIs use the ANSI code page (CP932 on a Japanese PC), so non-ASCII paths and
// captions would not survive them.
#include <optional>
#include <string>
#include <vector>

namespace odeum::runner {
// A missing variable is distinct from an empty one.
std::optional<std::string> environment_utf8(const char* name);
// The arguments after the program name.
std::vector<std::string> arguments_utf8(int argc, char** argv);

// Windows consoles interpret this process's output as UTF-8 for its lifetime; no effect elsewhere.
class Utf8Console {
public:
    Utf8Console();
    ~Utf8Console();
    Utf8Console(const Utf8Console&) = delete;
    Utf8Console& operator=(const Utf8Console&) = delete;
private:
    unsigned previous_ = 0;
};
}
