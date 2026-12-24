// Domain: remote-runner
#include "odeum/remote_play/input.hpp"

#include <map>
#include <utility>

namespace odeum::remote_play {
namespace {

// Windows virtual-key codes (WinUser.h), written out so the table needs no Windows header.
const std::map<std::string, VirtualKey>& table() {
    static const std::map<std::string, VirtualKey> keys = [] {
        std::map<std::string, VirtualKey> m;
        for (char c = 'A'; c <= 'Z'; ++c) m[std::string(1, c)] = {static_cast<std::uint16_t>(c), false};
        for (char c = '0'; c <= '9'; ++c) m[std::string(1, c)] = {static_cast<std::uint16_t>(c), false};
        for (int i = 1; i <= 12; ++i) m["F" + std::to_string(i)] = {static_cast<std::uint16_t>(0x70 + i - 1), false};
        const std::pair<const char*, VirtualKey> named[] = {
            {"Enter", {0x0D, false}},       {"Escape", {0x1B, false}},       {"Space", {0x20, false}},
            {"Tab", {0x09, false}},         {"Backspace", {0x08, false}},    {"Shift", {0x10, false}},
            {"Ctrl", {0x11, false}},        {"Alt", {0x12, false}},          {"CapsLock", {0x14, false}},
            {"Up", {0x26, true}},           {"Down", {0x28, true}},          {"Left", {0x25, true}},
            {"Right", {0x27, true}},        {"Insert", {0x2D, true}},        {"Delete", {0x2E, true}},
            {"Home", {0x24, true}},         {"End", {0x23, true}},           {"PageUp", {0x21, true}},
            {"PageDown", {0x22, true}},     {"Minus", {0xBD, false}},        {"Equal", {0xBB, false}},
            {"BracketLeft", {0xDB, false}}, {"BracketRight", {0xDD, false}}, {"Semicolon", {0xBA, false}},
            {"Quote", {0xDE, false}},       {"Comma", {0xBC, false}},        {"Period", {0xBE, false}},
            {"Slash", {0xBF, false}},       {"Backslash", {0xDC, false}},    {"Backquote", {0xC0, false}},
        };
        for (const auto& [name, key] : named) m[name] = key;
        return m;
    }();
    return keys;
}

} // namespace

std::optional<VirtualKey> virtual_key_of(const std::string& name) {
    const auto& keys = table();
    const auto  it   = keys.find(name);
    if (it == keys.end()) return std::nullopt;
    return it->second;
}

} // namespace odeum::remote_play
