// Domain: remote-runner
// @implements SPEC-odeum-remote-play-lib
#include "capture_process.hpp"

namespace odeum::remote_play {

std::string quote_windows_arg(const std::string& arg) {
    if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) return arg;
    std::string out = "\"";
    std::size_t backslashes = 0;
    for (const char c : arg) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        if (c == '"') out.append(backslashes * 2 + 1, '\\');
        else out.append(backslashes, '\\');
        backslashes = 0;
        out.push_back(c);
    }
    out.append(backslashes * 2, '\\');   // before the closing quote
    out.push_back('"');
    return out;
}

} // namespace odeum::remote_play
