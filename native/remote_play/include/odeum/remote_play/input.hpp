// Domain: remote-runner
#pragma once
// Input into a top-level window found by its exact title (brought to the
// front first): keys, pointer, wheel. Windows uses SendInput; other systems
// refuse every call.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace odeum::remote_play {

struct VirtualKey {
    std::uint16_t vk       = 0;       ///< Windows virtual-key code
    bool          extended = false;   ///< arrows, Insert/Delete/Home/End/PageUp/PageDown
};

/// "A".."Z", "0".."9", "F1".."F12", "Enter", "Escape", "Space", "Tab", "Backspace",
/// "Shift", "Ctrl", "Alt", "CapsLock", "Up", "Down", "Left", "Right", "Insert",
/// "Delete", "Home", "End", "PageUp", "PageDown", "Minus", "Equal", "BracketLeft",
/// "BracketRight", "Semicolon", "Quote", "Comma", "Period", "Slash", "Backslash",
/// "Backquote". Anything else is not a key.
std::optional<VirtualKey> virtual_key_of(const std::string& name);

enum class PointerPhase { Down, Up, Move };

class DesktopInput {
public:
    virtual ~DesktopInput() = default;
    virtual bool supported() const = 0;
    virtual bool key(const std::string& window, VirtualKey key, bool down, std::string& err) = 0;
    /// x / y in 0..1 of the client area (top-left origin), clamped; button 0 left, 1 middle, 2 right.
    virtual bool pointer(const std::string& window, double x, double y, int button, PointerPhase phase,
                         std::string& err) = 0;
    /// notches > 0 scroll up; clamped to -10..10.
    virtual bool wheel(const std::string& window, double x, double y, int notches, std::string& err) = 0;
};

std::shared_ptr<DesktopInput> make_desktop_input();

} // namespace odeum::remote_play
