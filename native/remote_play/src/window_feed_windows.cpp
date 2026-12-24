// Domain: remote-runner
#include "window_feed_windows.hpp"
#include "window_bitmap_windows.hpp"
#include "../../presenter/platform/windows/windows_text.hpp"
#include "../../presenter/platform/windows/graphics_capture_source.hpp"
#include <roapi.h>
#include <atomic>
#include <chrono>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace odeum::remote_play {
namespace {
using presenter::windows::widen;
class Apartment {
public:
    Apartment() {
        if (FAILED(RoInitialize(RO_INIT_MULTITHREADED))) throw std::runtime_error("Windows Runtime initialization failed");
    }
    ~Apartment() { RoUninitialize(); }
};

HWND unique_window(const std::string& title) {
    const auto name = widen(title);
    if (name.empty() || name.find(L'\0') != std::wstring::npos) throw std::invalid_argument("window title is required");
    HWND window = FindWindowExW(nullptr, nullptr, nullptr, name.c_str());
    if (!window || !IsWindowVisible(window) || IsIconic(window)) throw std::runtime_error("target window unavailable");
    if (FindWindowExW(nullptr, window, nullptr, name.c_str())) throw std::runtime_error("ambiguous window title");
    return window;
}
}

void feed_window(std::stop_token stop, const CaptureTarget& target, const BitmapSink& write,
                 std::promise<std::string> ready, const std::function<void()>& end) {
    bool started = false;
    std::atomic<bool> closed{false};
    const auto finish = [&] { if (!closed.exchange(true)) end(); };
    try {
        Apartment apartment;
        HWND window = unique_window(target.window);
        WindowBitmap reader;
        std::mutex mutex;
        std::shared_ptr<const std::vector<std::uint8_t>> latest;
        const auto period = std::chrono::microseconds(1000000 / target.fps);
        // Destroy the source before the frame sink's captured state. stop() drains WGC callbacks.
        presenter::windows::GraphicsCaptureSource source;
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): a Win32 handle is stored in the capture target's id (§C2.5)
        source.start_window(reinterpret_cast<std::uintptr_t>(window), [&](const presenter::VideoFrame& frame) {
            auto pixels = reader.read(window, frame);
            if (pixels.empty()) return;
            auto next = std::make_shared<const std::vector<std::uint8_t>>(std::move(pixels));
            std::lock_guard lock(mutex);
            latest = std::move(next);
        }, [&](const std::string&) { finish(); });
        ready.set_value({});
        started = true;
        // Continue the RTP clock and periodic keyframes even while the game image is static.
        while (!stop.stop_requested() && !closed.load()) {
            const auto next = std::chrono::steady_clock::now() + period;
            std::shared_ptr<const std::vector<std::uint8_t>> image;
            {
                std::lock_guard lock(mutex);
                image = latest;
            }
            if (image && !write(*image)) break;
            std::this_thread::sleep_until(next);
        }
    } catch (const std::exception& e) {
        if (!started) ready.set_value(e.what());
    }
    finish();
}
}
