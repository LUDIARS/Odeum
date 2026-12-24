// Domain: program-production
#pragma once
#include "augur/contract_runtime.hpp"
#include "../native/program/core/media_codecs.hpp"
#include <cstdint>
#include <optional>

namespace odeum::contracts {
// C-27: a picture older than the limit is never shown.
inline const auto program_stale_input_checks = augur::post_only(
    [](const std::optional<program::Nv12Picture>& picture, std::int64_t now_us, std::int64_t max_age_ms) {
        return !picture || now_us - picture->timestamp_us <= max_age_ms * 1000;
    });
}
