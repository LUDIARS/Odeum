// Domain: remote-runner
#pragma once
#include "../../presenter/core/capture_source.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <vector>

namespace odeum::remote_play {
// Reads only client pixels from a WGC window texture. Each bitmap carries its own dimensions.
class WindowBitmap {
public:
    std::vector<std::uint8_t> read(HWND window, const presenter::VideoFrame& frame);
private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging_;
    UINT width_{}, height_{};
};
}
