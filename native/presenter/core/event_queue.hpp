// Domain: live-presenter
// @implements SPEC-ODEUM-PRESENTER-STRUCTURE
#pragma once
#include <functional>
#include <mutex>
#include <vector>

namespace odeum::presenter {
// Hands work from network, capture and OS callback threads to the UI thread, which owns every
// piece of presenter state. post() never blocks on the UI; drain() runs what was posted so far.
// Thread-safety: thread-safe for post(); drain() belongs to the UI thread. Work runs without the
// lock held, so it may post more work.
class EventQueue {
public:
    void post(std::function<void()> work);
    // Returns how many items ran. Work posted while draining runs on the next drain.
    std::size_t drain();
private:
    std::mutex mutex_;
    std::vector<std::function<void()>> items_;
};
}
