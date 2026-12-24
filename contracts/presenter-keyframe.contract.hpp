// Domain: live-presenter
#pragma once
#include "augur/contract_runtime.hpp"
#include <concepts>
#include <cstddef>
#include <span>

namespace odeum::contracts {
// C-11: the answer is a plain yes or no. The compiler decides it: another result type does not build.
inline const auto presenter_keyframe_checks = augur::post_only([](const std::same_as<bool> auto&, std::span<const std::byte>) {
    return true;
});
}
