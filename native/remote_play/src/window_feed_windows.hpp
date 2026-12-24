// Domain: remote-runner
#pragma once
#include "odeum/remote_play/target.hpp"
#include <cstdint>
#include <vector>
#include <functional>
#include <future>
#include <stop_token>

namespace odeum::remote_play {
using BitmapSink = std::function<bool(const std::vector<std::uint8_t>&)>;

// Runs on the producer thread. end() interrupts the encoder if it is waiting for a frame.
void feed_window(std::stop_token stop, const CaptureTarget& target, const BitmapSink& write,
                 std::promise<std::string> ready, const std::function<void()>& end);
}
