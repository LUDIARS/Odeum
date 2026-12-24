// Domain: remote-runner
// SPEC-odeum-remote-play-one-capture: exercise the same HWND selection, WGC readback and
// frame pump as Studio. The synthetic target stays covered while its content changes.
#include "../remote_play/src/window_feed_windows.hpp"
#include <windows.h>
#include <atomic>
#include <chrono>
#include <concepts>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace std::chrono_literals;
constexpr COLORREF blue = RGB(0, 0, 255), green = RGB(0, 255, 0), red = RGB(255, 0, 0);
constexpr wchar_t fixture_class[] = L"OdeumRemotePlayFixture";
LRESULT CALLBACK paint(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message != WM_PAINT) return DefWindowProcW(window, message, w, l);
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(window, &paint);
    SetDCBrushColor(dc, static_cast<COLORREF>(GetWindowLongPtrW(window, GWLP_USERDATA)));
    FillRect(dc, &paint.rcPaint, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    EndPaint(window, &paint);
    return 0;
}

class Window {
public:
    explicit Window(const std::wstring& title, COLORREF color) {
        handle_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, fixture_class, title.c_str(), WS_POPUP,
                                  50, 50, 160, 120, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!handle_) throw std::runtime_error("fixture window creation failed");
        set_color(color);
        SetWindowPos(handle_, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE);
        UpdateWindow(handle_);
    }
    ~Window() { close(); }
    void close() { if (handle_) { DestroyWindow(handle_); handle_ = nullptr; } }
    HWND handle() const { return handle_; }
    void set_color(COLORREF color) {
        SetWindowLongPtrW(handle_, GWLP_USERDATA, static_cast<LONG_PTR>(color));
        RedrawWindow(handle_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    }
private:
    HWND handle_{};
};

template<std::predicate Predicate> void await(Predicate done, const char* error) {
    auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!done()) {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error(error);
        std::this_thread::sleep_for(5ms);
    }
}

COLORREF center_pixel(const std::vector<std::uint8_t>& frame) {
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER info{};
    if (frame.size() < sizeof(file) + sizeof(info)) throw std::runtime_error("short bitmap");
    std::memcpy(&file, frame.data(), sizeof(file));
    std::memcpy(&info, frame.data() + sizeof(file), sizeof(info));
    if (file.bfType != 0x4d42 || info.biWidth < 2 || info.biHeight >= -1 || info.biBitCount != 32)
        throw std::runtime_error("unexpected bitmap format");
    const auto index = file.bfOffBits + (static_cast<std::size_t>(-info.biHeight / 2) * info.biWidth + info.biWidth / 2) * 4;
    return RGB(frame.at(index + 2), frame.at(index + 1), frame.at(index));
}

void check_overlap() {
    WNDCLASSW klass{};
    klass.hInstance = GetModuleHandleW(nullptr);
    klass.lpfnWndProc = paint;
    klass.lpszClassName = fixture_class;
    if (!RegisterClassW(&klass)) throw std::runtime_error("fixture class registration failed");
    const auto title = "Odeum WGC fixture " + std::to_string(GetCurrentProcessId());
    const std::wstring wide_title(title.begin(), title.end());
    Window game(wide_title, blue);
    std::atomic<bool> saw_blue{}, saw_green{}, saw_red{}, ended{};
    std::promise<std::string> startup;
    auto result = startup.get_future();
    std::jthread producer([&](std::stop_token stop) {
        odeum::remote_play::feed_window(stop, {"fixture", title, 30}, [&](const auto& frame) {
            const auto color = center_pixel(frame);
            if (color == blue) saw_blue = true;
            if (color == green) saw_green = true;
            if (color == red) saw_red = true;
            return true;
        }, std::move(startup), [&] { ended = true; });
    });
    await([&] { return result.wait_for(0s) == std::future_status::ready; }, "capture startup timeout");
    if (auto error = result.get(); !error.empty()) throw std::runtime_error(error);
    await([&] { return saw_blue.load(); }, "missing initial game frame");
    Window cover(wide_title + L" cover", red);
    RECT bounds{};
    GetWindowRect(cover.handle(), &bounds);
    if (WindowFromPoint({(bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2}) != cover.handle())
        throw std::runtime_error("fixture did not cover the game");
    game.set_color(green);
    await([&] { return saw_green.load(); }, "covered game did not deliver a fresh frame");
    game.close();
    Window replacement(wide_title, red);
    await([&] { return ended.load(); }, "capture continued after the target closed");
    producer.join();
    if (saw_red.load()) throw std::runtime_error("cover or replacement appeared in the stream");
}
}

int main() {
    wchar_t flag[2]{};
    if (GetEnvironmentVariableW(L"ODEUM_TEST_INTERACTIVE_CAPTURE", flag, 2) != 1 || flag[0] != L'1') {
        std::cout << "Requires an interactive Windows desktop and ODEUM_TEST_INTERACTIVE_CAPTURE=1\n";
        return 77;
    }
    try { check_overlap(); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
}
