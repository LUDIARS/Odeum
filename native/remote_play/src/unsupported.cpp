// Domain: remote-runner
// @implements SPEC-odeum-remote-play-lib
// Systems other than Windows: window capture and window input
// (SendInput) have no backend, so both refuse instead of switching path.
#include "capture_process.hpp"
#include "odeum/remote_play/input.hpp"

namespace odeum::remote_play {
namespace {

class UnsupportedInput final : public DesktopInput {
public:
    bool supported() const override { return false; }
    bool key(const std::string&, VirtualKey, bool, std::string& err) override { return refuse(err); }
    bool pointer(const std::string&, double, double, int, PointerPhase, std::string& err) override { return refuse(err); }
    bool wheel(const std::string&, double, double, int, std::string& err) override { return refuse(err); }

private:
    static bool refuse(std::string& err) {
        err = "unsupported";
        return false;
    }
};

} // namespace

std::shared_ptr<DesktopInput> make_desktop_input() { return std::make_shared<UnsupportedInput>(); }

std::unique_ptr<CaptureProcess> CaptureProcess::start(const std::string&, const CaptureTarget&,
                                                      int, LineFn, ExitFn, std::string& err) {
    err = "window capture is supported on Windows only";
    return nullptr;
}

} // namespace odeum::remote_play
