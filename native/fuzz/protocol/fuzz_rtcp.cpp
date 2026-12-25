// Domain: live-protocol
// @implements SPEC-ODEUM-NATIVE-REVIEW-TESTS
// libFuzzer entry: RTCP keyframe requests from a peer (protocol/rtcp.cpp).
#include <odeum/rtcp.hpp>
#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): only views the same bytes as another byte type (§C2.5)
    (void)odeum::is_keyframe_request({reinterpret_cast<const std::byte*>(data), size});
    return 0;
}
