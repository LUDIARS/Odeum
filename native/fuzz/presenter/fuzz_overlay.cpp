// Domain: live-presenter
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: relay messages, one per line, applied to the presenter's overlay (presenter/core
// overlay_state.cpp). A message that passed parse_message must never make apply() throw.
#include "../fuzz_input.hpp"
#include "core/overlay_state.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::presenter;
    OverlayState state;
    Millis now = 1000;
    odeum_fuzz::for_each_part(odeum_fuzz::text(data, size), '\n', [&](std::string_view line) {
        odeum::Message message;
        try {
            message = odeum::parse_message(line);
        } catch (const odeum::ProtocolError&) {
            return;
        }
        (void)state.apply(message, now);
        const auto heat = state.heat(now);
        odeum_fuzz::require(heat >= 0 && heat <= 1, "heat is not within 0..1");
        odeum_fuzz::require(state.good_total() >= 0, "the good total went negative");
        now += 700;
        state.expire(now);
    });
    state.reset();
    return 0;
}
