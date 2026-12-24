// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/program/core/program_settings.hpp"

namespace odeum::contracts {
// C-26: settings that pass are inside the programme's ranges.
inline const auto program_settings_checks = augur::post_only([](const program::ProgramSettings& settings) {
    return settings.video_bitrate_kbps >= 6000 && settings.video_bitrate_kbps <= 10000 && settings.keyframe_interval_s >= 1 &&
        settings.keyframe_interval_s <= 4 && settings.b_frames >= 0 && settings.b_frames <= 2 && settings.volume >= 0 && settings.volume <= 2;
});
}
