// Domain: live-relay
#include "contract_check.hpp"
#include "rtc_exit.hpp"
#include "signing.hpp"
#include "authentication.hpp"
#include "hub.hpp"
#include "../../contracts/burst.contract.hpp"
#include "../../contracts/hub-join.contract.hpp"
#include "../../contracts/hub-leave.contract.hpp"
#include "../../contracts/media-refresh.contract.hpp"
#include "../../contracts/poll.contract.hpp"
#include "../../contracts/protocol.contract.hpp"
#include "../../contracts/reactions.contract.hpp"
#include "../../contracts/service.contract.hpp"
#include "../../contracts/slot.contract.hpp"
#include "../../contracts/ticket.contract.hpp"
#include "../../contracts/viewer-slot.contract.hpp"
using namespace odeum;
using namespace odeum::relay;
using namespace odeum::contracts;

// Each contract is held against what the relay really returns, then against a broken result.
namespace {
void protocol() {
    // C-1: the first and the last message type, so a type added at the end needs the contract's bound moved.
    const std::string_view first = R"({"type":"welcome","sid":"s","role":"viewer","self":{"sub":"u","name":"N"},"ice_servers":[]})";
    const std::string_view last = R"({"type":"track.closed","mids":["input1-1"]})";
    for (const auto wire : {first, last}) check(holds(protocol_checks, parse_message(wire), wire), "C-1 holds");
    for (const int type : {-1, static_cast<int>(MessageType::track_closed) + 1})
        check(!holds(protocol_checks, Message{static_cast<MessageType>(type), {}}, first), "C-1 broken by an unknown type");
}

void tickets() {
    SigningKey key;
    const Json keys = {{"key", key.pem()}};
    const TicketVerifier verifier(keys);
    Json claims = {{"iss", "glab"}, {"aud", "odeum-relay"}, {"sub", "u"}, {"name", "N"}, {"sid", "s"}, {"exp", 1300}, {"jti", "nonce"}};
    // C-2: every role a ticket may carry.
    for (const auto role : {"presenter", "viewer", "service", "producer"}) {
        claims["role"] = role;
        const auto wire = key.sign(claims);
        check(holds(ticket_checks, verifier.verify(wire, 1000), wire, std::int64_t{1000}), "C-2 holds");
    }
    const Ticket good{"u", "N", "s", "j", Role::viewer, 1300};
    const auto broken = [&](auto change) {
        auto ticket = good; change(ticket);
        return !holds(ticket_checks, ticket, "", std::int64_t{1000});
    };
    check(broken([](Ticket& t) { t.sub.clear(); }), "C-2 broken by an empty subject");
    check(broken([](Ticket& t) { t.role = Role::overlay; }), "C-2 broken by the relay-internal role");
    check(broken([](Ticket& t) { t.exp = 1000; }) && broken([](Ticket& t) { t.exp = 1301; }), "C-2 broken by the expiry");

    // C-6
    Authentication auth(keys);
    claims["role"] = "service"; claims["jti"] = "service-nonce"; claims.erase("sid");
    const auto bearer = "Bearer " + key.sign(claims);
    check(holds(service_checks, authorize_sessions(auth, bearer, 1000), auth, bearer, std::int64_t{1000}), "C-6 holds");
    check(!holds(service_checks, good, auth, bearer, std::int64_t{1000}), "C-6 broken by a viewer");
}

void reactions() {
    Reactions state(0);
    const auto good = parse_message(R"({"type":"good","count":30})");
    // C-3: a full second's worth, then the part that no longer fits.
    for (int i = 0; i < 2; ++i) check(holds(reactions_checks, state.accept("u", good, 0), "u", good, Millis{0}), "C-3 holds");
    for (const int accepted : {-1, 31}) check(!holds(reactions_checks, ReactionResult{accepted, false}, "u", good, Millis{0}), "C-3 broken");
    // C-5
    check(holds(burst_checks, state.flush(100), Millis{100}), "C-5 holds while nothing is due");
    const auto burst = state.flush(250);
    check(burst && holds(burst_checks, burst, Millis{250}), "C-5 holds for a burst");
    check(!holds(burst_checks, std::optional<Json>({{"good", 0}, {"stamps", Json::object()}}), Millis{250}), "C-5 broken by an empty burst");

    // C-4
    Poll poll;
    poll.open(parse_message(R"({"type":"poll.open","poll_id":"p","question":"Q","choices":["A","B"],"multi":true})").body, 0);
    const std::vector<int> both{0, 1};
    check(holds(poll_checks, poll.answer("u", "p", both), "u", "p", both), "C-4 holds");
    for (const auto& tally : {Json{{"counts", {2, 0}}, {"answered", 1}}, Json{{"counts", {-1, 0}}, {"answered", 1}},
             Json{{"counts", {1}}, {"answered", 1}}, Json{{"counts", {1, 0, 0, 0, 0, 0, 0}}, {"answered", 1}}})
        check(!holds(poll_checks, tally, "u", "p", both), "C-4 broken");
}

void slots() {
    // C-13
    for (const auto slot : {"program", "input1", "input4"}) {
        require_slot(slot, 4);
        check(holds(slot_checks, slot, std::size_t{4}), "C-13 holds");
    }
    for (const auto slot : {"input5", "input0", "input01", "main", ""}) check(!holds(slot_checks, slot, std::size_t{4}), "C-13 broken");
    // C-14
    for (const std::set<std::string>& live : {std::set<std::string>{}, {"input3", "input2"}, {"input1", "program"}, {"input8", "input7"}})
        check(holds(viewer_slot_checks, viewer_slot(live), live), "C-14 holds");
    const std::set<std::string> live{"input3", "input2"};
    for (const std::optional<std::string>& wrong : {std::optional<std::string>{}, {"input3"}, {"program"}})
        check(!holds(viewer_slot_checks, wrong, live), "C-14 broken");
    check(!holds(viewer_slot_checks, std::optional<std::string>{"input2"}, std::set<std::string>{"input2", "program"}), "C-14 broken by passing over program");
}

void hub() {
    boost::asio::io_context io;
    Config config;
    config.max_viewers = 1;
    Hub hub(io, config);
    const auto joins = [&](std::uint64_t id, const Ticket& ticket, Admission admission = Admission::ticket) {
        hub.join(id, ticket, [](const Json&) {}, [] {}, 0, 1, admission);
        return holds(hub_join_checks, id, ticket, admission);
    };
    // C-15: who may join, and the codes a refusal carries.
    const Ticket presenter{"p", "P", "room", "p", Role::presenter, 9999}, viewer{"v", "V", "room", "v", Role::viewer, 9999},
        overlay{"o", "O", "room", "o", Role::overlay, 9999}, producer{"x", "X", "other", "x", Role::producer, 9999},
        service{"s", "S", "room", "s", Role::service, 9999};
    check(joins(1, presenter) && joins(2, viewer) && joins(3, overlay, Admission::overlay) && joins(4, producer), "C-15 holds");
    check(!holds(hub_join_checks, std::uint64_t{5}, service), "C-15 broken by a service ticket");
    auto beyond = presenter;
    beyond.slot = "input8";
    config.max_inputs = 4;
    for (const auto& refused : {service, presenter, viewer, producer, beyond})
        check(refuses<ProtocolError>([&] { joins(9, refused); }, hub_join_refusal), "C-15 refusal code");
    check(!hub_join_refusal(ProtocolError("invalid_ticket", "")), "C-15 broken by another code");
    // C-16, and C-17's rule that ids start at 1 (MediaRoom::refresh is private; Hub::join reached it above).
    hub.leave(2, viewer.sid);
    check(holds(hub_leave_checks, std::uint64_t{2}, viewer.sid) && !holds(hub_leave_checks, std::uint64_t{2}, std::string{}), "C-16");
    check(holds(media_refresh_checks, std::uint64_t{2}) && !holds(media_refresh_checks, std::uint64_t{0}), "C-17");
}
}

int main() { return finish_rtc(run([] { protocol(); tickets(); reactions(); slots(); hub(); })); }
