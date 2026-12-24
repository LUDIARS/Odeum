// Domain: remote-runner
#include "window_bitmap_windows.hpp"
#include <dwmapi.h>
#include <cstring>
#include <stdexcept>

namespace odeum::remote_play {
namespace {
class PhysicalCoordinates {
public:
    PhysicalCoordinates() : previous_(SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {}
    ~PhysicalCoordinates() { if (previous_) SetThreadDpiAwarenessContext(previous_); }
private:
    DPI_AWARENESS_CONTEXT previous_;
};

// WGC's content size can change before its texture pool, or before the window geometry catches up.
bool client_box(HWND window, const presenter::VideoFrame& frame, D3D11_BOX& box) {
    PhysicalCoordinates physical;
    RECT bounds{}, client{};
    if (IsIconic(window) || !GetClientRect(window, &client) || client.right < 2 || client.bottom < 2) return false;
    auto matches_frame = [&] { return bounds.right - bounds.left == frame.width && bounds.bottom - bounds.top == frame.height; };
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds))) || !matches_frame()) {
        if (!GetWindowRect(window, &bounds) || !matches_frame()) return false;
    }
    POINT origin{};
    if (!ClientToScreen(window, &origin)) return false;
    const LONG x = origin.x - bounds.left, y = origin.y - bounds.top;
    if (x < 0 || y < 0 || x + client.right > frame.width || y + client.bottom > frame.height) return false;
    box = {static_cast<UINT>(x), static_cast<UINT>(y), 0, static_cast<UINT>(x + client.right),
           static_cast<UINT>(y + client.bottom), 1};
    return true;
}
}

std::vector<std::uint8_t> WindowBitmap::read(HWND window, const presenter::VideoFrame& frame) {
    auto* texture = static_cast<ID3D11Texture2D*>(frame.native.get());
    D3D11_BOX box{};
    if (!texture || !client_box(window, frame, box)) return {};
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if (box.right > desc.Width || box.bottom > desc.Height) return {};
    const UINT w = box.right - box.left, h = box.bottom - box.top;
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    texture->GetDevice(&device);
    if (!staging_ || w != width_ || h != height_) {
        desc.Width = w;
        desc.Height = h;
        desc.ArraySize = desc.MipLevels = 1;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.BindFlags = desc.MiscFlags = 0;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, staging_.ReleaseAndGetAddressOf())))
            throw std::runtime_error("window readback allocation failed");
        width_ = w;
        height_ = h;
    }
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(&context);
    context->CopySubresourceRegion(staging_.Get(), 0, 0, 0, 0, texture, 0, &box);
    constexpr DWORD offset = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    const UINT stride = w * 4;
    std::vector<std::uint8_t> image(offset + static_cast<std::size_t>(stride) * h);
    BITMAPFILEHEADER file{};
    file.bfType = 0x4d42;
    file.bfOffBits = offset;
    file.bfSize = static_cast<DWORD>(image.size());
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(w);
    info.biHeight = -static_cast<LONG>(h); // top-down BGRA
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biCompression = BI_RGB;
    std::memcpy(image.data(), &file, sizeof(file));
    std::memcpy(image.data() + sizeof(file), &info, sizeof(info));
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(staging_.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
        throw std::runtime_error("window readback failed");
    for (UINT y = 0; y < h; ++y)
        std::memcpy(image.data() + offset + static_cast<std::size_t>(y) * stride,
                    static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch, stride);
    context->Unmap(staging_.Get(), 0);
    return image;
}
}
