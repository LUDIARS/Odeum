// Domain: live-presenter
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: odeum-presenter's settings file (presenter/core presenter_settings.cpp).
#include "../fuzz_input.hpp"
#include "core/presenter_settings.hpp"
#include <stdexcept>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::presenter;
    try {
        const auto settings = settings_from_text(odeum_fuzz::text(data, size));
        odeum_fuzz::require(settings_from_json(settings_to_json(settings)) == settings, "saved settings do not read back as themselves");
    } catch (const std::invalid_argument&) {
    }
    return 0;
}
