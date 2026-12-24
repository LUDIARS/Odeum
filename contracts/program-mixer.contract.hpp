// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include <algorithm>
#include <vector>

namespace odeum::contracts {
// C-19: 20 ms of 48 kHz stereo, never outside [-1, 1].
inline const auto program_mixer_checks = augur::post_only([](const std::vector<float>& samples, const auto&...) {
    return samples.size() == 1920 && std::all_of(samples.begin(), samples.end(), [](float sample) { return sample >= -1.f && sample <= 1.f; });
});
}
