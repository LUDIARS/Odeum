// Domain: live-presenter
#include "graphics_capture_source.hpp"
#include "windows_text.hpp"
#include <windows.h>
#include <dwmapi.h>
#include <d3d11_4.h>
#include <roapi.h>
#include <windows.foundation.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <wrl/client.h>
#include <wrl/event.h>
#include <wrl/wrappers/corewrappers.h>
#include <algorithm>
#include <charconv>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <stdexcept>

// WRL over the ABI interfaces rather than C++/WinRT, so any Windows 10 SDK builds this file.
namespace odeum::presenter::windows {
namespace capture = ABI::Windows::Graphics::Capture;
using ABI::Windows::Foundation::IClosable;
using ABI::Windows::Foundation::ITypedEventHandler;
using ABI::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice;
using ABI::Windows::Graphics::DirectX::Direct3D11::IDirect3DSurface;
using ABI::Windows::Graphics::SizeInt32;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;

namespace {
constexpr std::string_view display_prefix = "display:", window_prefix = "window:";
constexpr auto pixel_format = ABI::Windows::Graphics::DirectX::DirectXPixelFormat_B8G8R8A8UIntNormalized;
using FrameArrivedHandler = ITypedEventHandler<capture::Direct3D11CaptureFramePool*, IInspectable*>;
using ItemClosedHandler = ITypedEventHandler<capture::GraphicsCaptureItem*, IInspectable*>;

void check(HRESULT result, const char* what) {
    if (SUCCEEDED(result)) return;
    std::ostringstream message;
    message << what << " failed (0x" << std::hex << std::setw(8) << std::setfill('0') << static_cast<unsigned long>(result) << ")";
    throw std::runtime_error(message.str());
}

template<class Factory> ComPtr<Factory> factory(const wchar_t* runtime_class) {
    ComPtr<Factory> result;
    check(RoGetActivationFactory(HStringReference(runtime_class).Get(), IID_PPV_ARGS(&result)), "RoGetActivationFactory");
    return result;
}

void close(IUnknown* object) {
    ComPtr<IClosable> closable;
    if (object && SUCCEEDED(object->QueryInterface(IID_PPV_ARGS(&closable)))) closable->Close();
}

bool supported() {
    try {
        boolean result = false;
        auto statics = factory<capture::IGraphicsCaptureSessionStatics>(RuntimeClass_Windows_Graphics_Capture_GraphicsCaptureSession);
        return SUCCEEDED(statics->IsSupported(&result)) && result;
    } catch (const std::runtime_error&) {
        return false;
    }
}

std::string hex_id(std::string_view prefix, std::uintptr_t value) {
    std::ostringstream id;
    id << prefix << std::hex << value;
    return id.str();
}

std::uintptr_t parse_id(const std::string& id, std::string_view prefix) {
    const auto digits = std::string_view(id).substr(prefix.size());
    std::uintptr_t value = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value, 16);
    if (error != std::errc{} || end != digits.data() + digits.size()) throw std::invalid_argument("Unknown capture target");
    return value;
}

struct Display { HMONITOR monitor; bool primary; int width, height; };

BOOL CALLBACK collect_display(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info))
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the EnumDisplayMonitors / EnumWindows LPARAM carries our own pointer back (§C2.5)
        reinterpret_cast<std::vector<Display>*>(data)->push_back({monitor, (info.dwFlags & MONITORINFOF_PRIMARY) != 0,
            info.rcMonitor.right - info.rcMonitor.left, info.rcMonitor.bottom - info.rcMonitor.top});
    return TRUE;
}

bool capturable(HWND window) {
    if (!IsWindowVisible(window) || GetAncestor(window, GA_ROOT) != window || IsIconic(window)) return false;
    if (GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return false;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == GetCurrentProcessId()) return false;
    BOOL cloaked = FALSE;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked || GetWindowTextLengthW(window) == 0) return false;
    RECT bounds{};
    return GetWindowRect(window, &bounds) && bounds.right - bounds.left >= 64 && bounds.bottom - bounds.top >= 64;
}

BOOL CALLBACK collect_window(HWND window, LPARAM data) {
    if (!capturable(window)) return TRUE;
    std::wstring title(static_cast<std::size_t>(GetWindowTextLengthW(window)) + 1, L'\0');
    title.resize(static_cast<std::size_t>(GetWindowTextW(window, title.data(), static_cast<int>(title.size()))));
    RECT bounds{};
    GetWindowRect(window, &bounds);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the EnumDisplayMonitors / EnumWindows LPARAM carries our own pointer back (§C2.5)
    reinterpret_cast<std::vector<CaptureTarget>*>(data)->push_back({hex_id(window_prefix, reinterpret_cast<std::uintptr_t>(window)),
        CaptureKind::window, narrow(title), bounds.right - bounds.left, bounds.bottom - bounds.top});
    return TRUE;
}

ComPtr<capture::IGraphicsCaptureItem> item_for(const CaptureTarget& target) {
    auto interop = factory<IGraphicsCaptureItemInterop>(RuntimeClass_Windows_Graphics_Capture_GraphicsCaptureItem);
    ComPtr<capture::IGraphicsCaptureItem> item;
    if (target.id.starts_with(display_prefix))
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): a Win32 handle is stored in the capture target's id (§C2.5)
        check(interop->CreateForMonitor(reinterpret_cast<HMONITOR>(parse_id(target.id, display_prefix)), IID_PPV_ARGS(&item)), "CreateForMonitor");
    else if (target.id.starts_with(window_prefix))
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): a Win32 handle is stored in the capture target's id (§C2.5)
        check(interop->CreateForWindow(reinterpret_cast<HWND>(parse_id(target.id, window_prefix)), IID_PPV_ARGS(&item)), "CreateForWindow");
    else throw std::invalid_argument("Unknown capture target");
    return item;
}

// Agile so the free-threaded pool can call it from its own threads.
template<class Handler, class Function> ComPtr<Handler> agile(Function function) {
    return Microsoft::WRL::Callback<Microsoft::WRL::Implements<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
        Handler, Microsoft::WRL::FtmBase>>(std::move(function));
}
}

struct GraphicsCaptureSource::Session {
    ComPtr<ID3D11Device> d3d;
    ComPtr<IDirect3DDevice> device;
    ComPtr<capture::IGraphicsCaptureItem> item;
    ComPtr<capture::IDirect3D11CaptureFramePool> pool;
    ComPtr<capture::IGraphicsCaptureSession> capture;
    EventRegistrationToken arrived{}, closed{};
    SizeInt32 size{};
    std::optional<CaptureRegion> region;
    std::mutex mutex;
    bool running = true;
    FrameSink frames;
    ErrorSink errors;

    void arrive(capture::IDirect3D11CaptureFramePool* sender) {
        std::lock_guard lock(mutex);
        if (!running) return;
        ComPtr<capture::IDirect3D11CaptureFrame> frame;
        if (FAILED(sender->TryGetNextFrame(&frame)) || !frame) return;
        try {
            SizeInt32 content{};
            check(frame->get_ContentSize(&content), "ContentSize");
            if (content.Width != size.Width || content.Height != size.Height) {
                // The window was resized: later frames come from a pool of the new size.
                size = content;
                check(sender->Recreate(device.Get(), pixel_format, 2, content), "Recreate");
            }
            if (content.Width >= 2 && content.Height >= 2) {
                ComPtr<IDirect3DSurface> surface;
                check(frame->get_Surface(&surface), "Surface");
                ComPtr<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess> access;
                check(surface.As(&access), "IDirect3DDxgiInterfaceAccess");
                ComPtr<ID3D11Texture2D> texture;
                check(access->GetInterface(IID_PPV_ARGS(&texture)), "GetInterface");
                int width = content.Width, height = content.Height;
                if (region) {
                    const auto rect = capture_pixels(*region, width, height);
                    D3D11_TEXTURE2D_DESC desc{};
                    texture->GetDesc(&desc);
                    desc.Width = static_cast<UINT>(rect.width);
                    desc.Height = static_cast<UINT>(rect.height);
                    desc.MipLevels = 1; desc.ArraySize = 1;
                    desc.Usage = D3D11_USAGE_DEFAULT;
                    desc.CPUAccessFlags = 0; desc.MiscFlags = 0;
                    ComPtr<ID3D11Texture2D> cropped;
                    check(d3d->CreateTexture2D(&desc, nullptr, &cropped), "Create cropped texture");
                    ComPtr<ID3D11DeviceContext> context;
                    d3d->GetImmediateContext(&context);
                    const D3D11_BOX box{static_cast<UINT>(rect.x), static_cast<UINT>(rect.y), 0,
                        static_cast<UINT>(rect.x + rect.width), static_cast<UINT>(rect.y + rect.height), 1};
                    context->CopySubresourceRegion(cropped.Get(), 0, 0, 0, 0, texture.Get(), 0, &box);
                    texture = std::move(cropped);
                    width = rect.width; height = rect.height;
                }
                ABI::Windows::Foundation::TimeSpan time{};
                frame->get_SystemRelativeTime(&time);
                VideoFrame video{width, height, time.Duration / 10,
                                 std::shared_ptr<void>(texture.Detach(), [](void* p) { static_cast<ID3D11Texture2D*>(p)->Release(); })};
                frames(video);
            }
        } catch (const std::exception& error) {
            running = false;
            errors(error.what());
        }
        close(frame.Get());
    }
};

GraphicsCaptureSource::GraphicsCaptureSource() = default;
GraphicsCaptureSource::~GraphicsCaptureSource() { stop(); }

std::vector<CaptureTarget> GraphicsCaptureSource::targets() {
    std::vector<Display> displays;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): LPARAM is how Win32 callbacks take a pointer (§C2.5)
    EnumDisplayMonitors(nullptr, nullptr, collect_display, reinterpret_cast<LPARAM>(&displays));
    std::stable_partition(displays.begin(), displays.end(), [](const Display& d) { return d.primary; });
    std::vector<CaptureTarget> result;
    for (std::size_t i = 0; i < displays.size(); ++i)
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): a Win32 handle is stored in the capture target's id (§C2.5)
        result.push_back({hex_id(display_prefix, reinterpret_cast<std::uintptr_t>(displays[i].monitor)), CaptureKind::display,
                          std::to_string(i + 1) + (displays[i].primary ? " (メイン)" : ""), displays[i].width, displays[i].height});
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): LPARAM is how Win32 callbacks take a pointer (§C2.5)
    EnumWindows(collect_window, reinterpret_cast<LPARAM>(&result));
    return result;
}

void GraphicsCaptureSource::start(const CaptureTarget& target, const StreamSettings&, FrameSink frames, ErrorSink errors) {
    start_session(target, std::move(frames), std::move(errors), false);
}

void GraphicsCaptureSource::start_window(std::uintptr_t hwnd, FrameSink frames, ErrorSink errors) {
    if (!hwnd) throw std::invalid_argument("Window handle is required");
    CaptureTarget target{hex_id(window_prefix, hwnd), CaptureKind::window, {}};
    start_session(target, std::move(frames), std::move(errors), true);
}

void GraphicsCaptureSource::start_session(const CaptureTarget& target, FrameSink frames, ErrorSink errors, bool remote_window) {
    stop();
    if (!supported()) throw std::runtime_error("Windows Graphics Capture is not available (Windows 10 1903 or later is required)");
    auto session = std::make_shared<Session>();
    if (target.region) {
        if (target.kind != CaptureKind::display) throw std::invalid_argument("Region capture requires a display");
        capture_pixels(*target.region, target.width, target.height);
        session->region = target.region;
    }
    session->frames = std::move(frames);
    session->errors = std::move(errors);
    ComPtr<ID3D11DeviceContext> context;
    check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                            D3D11_SDK_VERSION, &session->d3d, nullptr, &context), "D3D11CreateDevice");
    // The encoder copies frames on the pool's thread while the capture uses the same device.
    ComPtr<ID3D11Multithread> multithread;
    if (SUCCEEDED(session->d3d.As(&multithread))) multithread->SetMultithreadProtected(TRUE);
    ComPtr<IDXGIDevice> dxgi;
    check(session->d3d.As(&dxgi), "IDXGIDevice");
    ComPtr<IInspectable> inspectable;
    check(CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(), &inspectable), "CreateDirect3D11DeviceFromDXGIDevice");
    check(inspectable.As(&session->device), "IDirect3DDevice");
    session->item = item_for(target);
    check(session->item->get_Size(&session->size), "Size");
    auto pools = factory<capture::IDirect3D11CaptureFramePoolStatics2>(RuntimeClass_Windows_Graphics_Capture_Direct3D11CaptureFramePool);
    check(pools->CreateFreeThreaded(session->device.Get(), pixel_format, 2, session->size, &session->pool), "CreateFreeThreaded");
    check(session->pool->CreateCaptureSession(session->item.Get(), &session->capture), "CreateCaptureSession");
    ComPtr<capture::IGraphicsCaptureSession2> cursor;
    if (SUCCEEDED(session->capture.As(&cursor))) cursor->put_IsCursorCaptureEnabled(!remote_window);
#ifdef ____x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureSession3_INTERFACE_DEFINED__
    ComPtr<capture::IGraphicsCaptureSession3> border;
    if (!remote_window && SUCCEEDED(session->capture.As(&border))) border->put_IsBorderRequired(false); // Windows 11 only
#endif
    std::weak_ptr<Session> weak = session;
    check(session->pool->add_FrameArrived(agile<FrameArrivedHandler>([weak](capture::IDirect3D11CaptureFramePool* sender, IInspectable*) {
        if (auto self = weak.lock()) self->arrive(sender);
        return S_OK;
    }).Get(), &session->arrived), "FrameArrived");
    check(session->item->add_Closed(agile<ItemClosedHandler>([weak](capture::IGraphicsCaptureItem*, IInspectable*) {
        if (auto self = weak.lock()) {
            std::lock_guard lock(self->mutex);
            if (self->running) {
                self->running = false;
                self->errors("取り込み対象のウインドウが閉じられました");
            }
        }
        return S_OK;
    }).Get(), &session->closed), "Closed");
    check(session->capture->StartCapture(), "StartCapture");
    session_ = std::move(session);
}

void GraphicsCaptureSource::stop() {
    if (!session_) return;
    {
        std::lock_guard lock(session_->mutex);
        session_->running = false;
    }
    session_->pool->remove_FrameArrived(session_->arrived);
    session_->item->remove_Closed(session_->closed);
    close(session_->capture.Get());
    close(session_->pool.Get());
    session_.reset();
}

CapturePermission GraphicsCaptureSource::permission() { return supported() ? CapturePermission::granted : CapturePermission::denied; }
}
