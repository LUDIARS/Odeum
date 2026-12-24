// Domain: remote-runner
// @implements SPEC-ODEUM-RUNNER-MODULES
#pragma once
#ifdef _WIN32
// UTF-8 <-> UTF-16 for the W APIs, in one place for the runner's adapters.
#include <optional>
#include <string>
#include <string_view>

namespace odeum::runner {
// nullopt when the text is not UTF-8 or is longer than Win32 can take.
std::optional<std::wstring> widen_utf8(std::string_view text);
// What Windows hands out can hold unpaired surrogates; those become U+FFFD.
std::string narrow_utf16(std::wstring_view text);
}
#endif
