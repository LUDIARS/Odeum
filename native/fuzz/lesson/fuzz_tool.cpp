// Domain: ai-lesson
// @implements SPEC-ODEUM-NATIVE-REVIEW-FUZZ
// libFuzzer entry: a linked tool's POST bodies (lesson/input_limits.cpp, tool_desk.cpp) and the report
// it makes for its student (lesson/core classroom.cpp).
#include "../fuzz_input.hpp"
#include "catalog.hpp"
#include "classroom.hpp"
#include "input_limits.hpp"
#include "tool_desk.hpp"
#include <memory>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace odeum::lesson;
    static const auto plot = builtin_plots().front();
    static const std::shared_ptr<const LessonModel> model(make_provisional_model());
    const auto input = odeum_fuzz::text(data, size);
    ToolDesk desk([] { return std::string("ABCDEFGHJK"); }, [] { return std::string("token"); });
    (void)desk.issue({"class", "student"}, 0);
    try {
        (void)desk.redeem(input.substr(0, input.find('\n')), 1, input);
    } catch (const odeum::ProtocolError&) {
    }
    odeum_fuzz::require(!tool_display_name(input).empty() && tool_display_name(input).size() <= 40, "a tool's shown name is out of range");
    odeum::Json body;
    try {
        body = parse_tool_body(input);
    } catch (const odeum::ProtocolError&) {
        return 0;
    }
    if (!body.is_object()) return 0; // refused by Server::tool_progress
    int tokens = 0;
    Classroom classroom(plot, model, [&tokens] { return "token" + std::to_string(++tokens); });
    const auto student = classroom.admit("fuzz", "").student;
    classroom.from_console({{"type", "lesson.start"}}, 0);
    try {
        (void)classroom.from_tool(student, body, 1000);
    } catch (const std::exception&) {
        // The server answers every exception with an error message.
    }
    return 0;
}
