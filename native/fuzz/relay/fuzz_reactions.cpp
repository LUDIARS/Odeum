// Domain: live-relay
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: a viewer's and a presenter's messages, one per line, as the hub hands them to the
// reaction counters and the poll (relay/reactions.cpp, poll.cpp).
#include "../fuzz_input.hpp"
#include "poll.hpp"
#include "reactions.hpp"
#include <odeum/message.hpp>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::relay;
    using odeum::MessageType;
    Reactions reactions(0);
    Poll poll;
    Millis now = 0;
    odeum_fuzz::for_each_part(odeum_fuzz::text(data, size), '\n', [&](std::string_view line) {
        now += 90;
        try {
            const auto message = odeum::parse_message(line);
            switch (message.type) {
            case MessageType::poll_open: poll.open(message.body, now); break;
            case MessageType::poll_close: (void)poll.close(message.body.at("poll_id")); break;
            case MessageType::poll_answer:
                (void)poll.answer("fuzz", message.body.at("poll_id"), message.body.at("choices").get<std::vector<int>>());
                break;
            case MessageType::good: case MessageType::stamp: case MessageType::comment: case MessageType::telop: case MessageType::submission:
                (void)reactions.accept("fuzz", message, now);
                break;
            default: break;
            }
        } catch (const odeum::ProtocolError&) {
        }
        // What the relay sends to everyone must be a message its own clients accept.
        if (const auto burst = reactions.flush(now)) (void)odeum::parse_message(burst->dump());
        if (const auto tally = poll.flush(now)) (void)odeum::parse_message(tally->dump());
        if (const auto current = poll.current()) (void)odeum::parse_message(current->dump());
    });
    return 0;
}
