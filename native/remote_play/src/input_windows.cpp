// Domain: remote-runner
// Windows DesktopInput: SendInput with scan codes and absolute pointer
// positions over the virtual desktop.
#include "odeum/remote_play/input.hpp"

#include "../../presenter/platform/windows/windows_text.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace odeum::remote_play {
namespace {
using presenter::windows::widen;

HWND find_window(const std::string& title, std::string& err) {
    const std::wstring wide = widen(title);
    HWND hwnd = FindWindowW(nullptr, wide.c_str());
    if (hwnd == nullptr) err = "window not found";
    return hwnd;
}

void bring_to_front(HWND hwnd) {
    if (GetForegroundWindow() == hwnd) return;
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
}

/// The client-area point (0..1) as SendInput's absolute coordinates.
bool absolute_point(HWND hwnd, double x, double y, LONG& ax, LONG& ay, std::string& err) {
    RECT client{};
    if (!GetClientRect(hwnd, &client) || client.right <= 0 || client.bottom <= 0) {
        err = "window has no client area";
        return false;
    }
    POINT p{static_cast<LONG>(std::lround(std::clamp(x, 0.0, 1.0) * (client.right - 1))),
            static_cast<LONG>(std::lround(std::clamp(y, 0.0, 1.0) * (client.bottom - 1)))};
    ClientToScreen(hwnd, &p);
    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = std::max(1, GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1);
    const int vh = std::max(1, GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1);
    ax = static_cast<LONG>(std::lround((p.x - vx) * 65535.0 / vw));
    ay = static_cast<LONG>(std::lround((p.y - vy) * 65535.0 / vh));
    return true;
}

INPUT mouse_input(LONG ax, LONG ay, DWORD flags, DWORD data = 0) {
    INPUT in{};
    in.type         = INPUT_MOUSE;
    in.mi.dx        = ax;
    in.mi.dy        = ay;
    in.mi.mouseData = data;
    in.mi.dwFlags   = flags | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    return in;
}

bool send(INPUT* inputs, UINT count, std::string& err) {
    if (SendInput(count, inputs, sizeof(INPUT)) != count) {
        err = "SendInput was blocked (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
}

class WindowsInput final : public DesktopInput {
public:
    bool supported() const override { return true; }

    bool key(const std::string& window, VirtualKey key, bool down, std::string& err) override {
        std::lock_guard<std::mutex> lock(mutex_);
        HWND hwnd = find_window(window, err);
        if (hwnd == nullptr) return false;
        bring_to_front(hwnd);
        INPUT in{};
        in.type       = INPUT_KEYBOARD;
        in.ki.wScan   = static_cast<WORD>(MapVirtualKeyW(key.vk, MAPVK_VK_TO_VSC));
        const DWORD up = down ? 0 : KEYEVENTF_KEYUP;
        const DWORD ex = key.extended ? KEYEVENTF_EXTENDEDKEY : 0;
        if (in.ki.wScan != 0) {
            in.ki.dwFlags = KEYEVENTF_SCANCODE | up | ex;
        } else {   // no scan code: send the virtual key
            in.ki.wVk     = key.vk;
            in.ki.dwFlags = up | ex;
        }
        return send(&in, 1, err);
    }

    bool pointer(const std::string& window, double x, double y, int button, PointerPhase phase,
                 std::string& err) override {
        std::lock_guard<std::mutex> lock(mutex_);
        HWND hwnd = find_window(window, err);
        if (hwnd == nullptr) return false;
        LONG ax = 0, ay = 0;
        if (!absolute_point(hwnd, x, y, ax, ay, err)) return false;
        if (phase != PointerPhase::Move) bring_to_front(hwnd);
        INPUT inputs[2];
        UINT  count     = 0;
        inputs[count++] = mouse_input(ax, ay, MOUSEEVENTF_MOVE);
        if (phase != PointerPhase::Move) {
            const bool d = phase == PointerPhase::Down;
            DWORD      flag;
            switch (button) {
                case 1: flag = d ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP; break;
                case 2: flag = d ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP; break;
                default: flag = d ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP; break;
            }
            inputs[count++] = mouse_input(ax, ay, flag);
        }
        return send(inputs, count, err);
    }

    bool wheel(const std::string& window, double x, double y, int notches, std::string& err) override {
        std::lock_guard<std::mutex> lock(mutex_);
        HWND hwnd = find_window(window, err);
        if (hwnd == nullptr) return false;
        LONG ax = 0, ay = 0;
        if (!absolute_point(hwnd, x, y, ax, ay, err)) return false;
        const int n = std::clamp(notches, -10, 10);
        INPUT inputs[2] = {mouse_input(ax, ay, MOUSEEVENTF_MOVE),
                           mouse_input(ax, ay, MOUSEEVENTF_WHEEL, static_cast<DWORD>(n * WHEEL_DELTA))};
        return send(inputs, 2, err);
    }

private:
    std::mutex mutex_;   // one input sequence at a time
};

} // namespace

std::shared_ptr<DesktopInput> make_desktop_input() { return std::make_shared<WindowsInput>(); }

} // namespace odeum::remote_play
