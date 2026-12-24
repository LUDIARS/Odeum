// Domain: program-production
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: odeum-program's settings file, ingest URL and stream key (program/core
// program_settings.cpp).
#include "../fuzz_input.hpp"
#include "core/program_settings.hpp"
#include <stdexcept>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::program;
    const auto input = odeum_fuzz::text(data, size);
    try {
        const auto settings = settings_from_text(input);
        odeum_fuzz::require(settings_from_json(settings_to_json(settings)) == settings, "saved settings do not read back as themselves");
    } catch (const std::invalid_argument&) {
    }
    try {
        const auto endpoint = parse_rtmps_url(input);
        odeum_fuzz::require(parse_rtmps_url(endpoint.tc_url) == endpoint, "an ingest URL does not read back as itself");
    } catch (const std::invalid_argument&) {
    }
    try {
        validate_stream_key(input);
    } catch (const std::invalid_argument&) {
    }
    return 0;
}
