// Domain: remote-runner
#pragma once
// What remote play captures: one game window (spec/feature/remote-play-library.md).
// Public headers stay readable from C++17 and expose no third-party types.
#include <string>

namespace odeum::remote_play {

constexpr int       kMinFps     = 5;
constexpr int       kMaxFps     = 60;
constexpr long long kMinBitrate = 250000;
constexpr long long kMaxBitrate = 20000000;

struct CaptureTarget {
    std::string name;               ///< the caller's id of the game (one capture per name)
    std::string window;             ///< exact title of the window
    int         fps     = 30;       ///< clamped to kMinFps..kMaxFps
    long long   bitrate = 4000000;  ///< bits per second, clamped to kMinBitrate..kMaxBitrate
    std::string cwd;                ///< working directory of ffmpeg ("" = inherit)
};

/// The target with fps / bitrate clamped into range.
CaptureTarget clamped(CaptureTarget target);

} // namespace odeum::remote_play
