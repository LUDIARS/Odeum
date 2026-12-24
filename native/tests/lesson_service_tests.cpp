// Domain: ai-lesson
#include "lesson_fixture.hpp"
#include "console_guard.hpp"
#include "prep_sheet.hpp"
#include "school.hpp"
#include "timeline.hpp"
#include <filesystem>
#include <fstream>
using namespace odeum;
using namespace odeum::lesson;

int main() { return run([] {
    check(builtin_plots().size() == 12, "3 Ergo courses plus 9 Unity courses (3 axes x 3)");
    School school(builtin_plots(), std::shared_ptr<const LessonModel>(make_provisional_model()), 60);
    rejects([&] { school.open("nope"); }, "unknown_plot");
    const auto opened = school.open("action-game");
    check(opened.code.size() == 10 && opened.id == "c1", "Join code is 10 symbols");
    check(school.resolve(opened.code, 0) == "c1", "Code resolves to its class");
    auto typed = opened.code; for (auto& c : typed) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    check(school.resolve(typed.substr(0, 5) + "-" + typed.substr(5), 0) == "c1", "Lowercase and hyphens are accepted");
    check(school.catalog().at("classes")[0].at("code") == opened.code && school.catalog().at("plots")[0].at("id") == "action-game", "Catalog lists plots and classes");
    check(school.plot("action-game") && !school.plot("x"), "Plot lookup");
    for (const auto id : {"action-lab", "fair-combat"}) {
        const auto plot = school.plot(id);
        check(plot != nullptr, "New course can be selected");
        int minutes = 0;
        for (const auto& section : plot->sections) minutes += section.minutes;
        check(minutes == plot->minutes, "Course section time matches its advertised length");
        check(!has_checked_steps(*plot), "Offline graphical exercises use honest manual completion");
    }
    const auto model = make_provisional_model();
    for (const auto id : {"mech-game-feel", "mech-fair-combat", "se-separation", "se-observer", "se-state-machine", "wf-playtest"}) {
        const auto plot = school.plot(id);
        check(plot != nullptr, "Unity exercise course is registered");
        check(plot->mode == LessonMode::exercise && plot->minutes == 90, "Unity exercise course is 90 min exercise mode");
        check(plot->push.private_questions && plot->push.failure_threshold == 2
            && plot->push.activity_nudge_percent == 50 && plot->push.cooldown_seconds == 120,
            "Unity exercise course uses private questions and 2-failure threshold");
        int minutes = 0;
        std::size_t assignments = 0;
        for (const auto& section : plot->sections) {
            minutes += section.minutes;
            if (section.activity) check(!section.activity->hints.empty(), "Unity exercise activities carry progressive hints");
            if (section.assignment) {
                ++assignments;
                check(section.assignment->steps.size() == 5 && !section.assignment->extra.empty(),
                    "Unity exercise assignment has 5 steps and stretch goal");
            }
        }
        check(minutes == plot->minutes && assignments == 1 && !has_checked_steps(*plot),
            "Unity exercise course time, manual 5-step assignment, and no tool checks");
        const auto timeline = build_timeline(*plot, *model);
        check(timeline.duration == static_cast<Millis>(plot->minutes) * 60'000, "Unity exercise timeline builds");
        check(!write_pptx(build_prep_sheet(*plot, timeline)).empty(), "Unity exercise prep sheet builds");
    }
    for (const auto id : {"mech-risk-reward", "wf-prototype", "wf-team-build"}) {
        const auto plot = school.plot(id);
        check(plot != nullptr, "Unity discussion course is registered");
        check(plot->mode == LessonMode::discussion && plot->minutes == 60, "Unity discussion course is 60 min discussion mode");
        int minutes = 0;
        for (const auto& section : plot->sections) {
            minutes += section.minutes;
            check(!section.assignment.has_value(), "Discussion course has no individual assignment");
        }
        check(minutes == plot->minutes && !has_checked_steps(*plot), "Unity discussion course time matches and has no checks");
        const auto timeline = build_timeline(*plot, *model);
        check(timeline.duration == static_cast<Millis>(plot->minutes) * 60'000, "Unity discussion timeline builds");
        check(!write_pptx(build_prep_sheet(*plot, timeline)).empty(), "Unity discussion prep sheet builds");
    }

    // Wrong codes are throttled service-wide; right codes are not counted.
    for (std::size_t i = 0; i < School::max_failures_per_minute; ++i) rejects([&] { school.resolve("ZZZZZZZZZZ", 1000); }, "class_not_found");
    rejects([&] { school.resolve(opened.code, 1000); }, "rate_limited");
    check(school.resolve(opened.code, 62'000) == "c1", "Throttle clears after a minute");

    auto& classroom = school.classroom("c1");
    const auto admission = classroom.admit("あおい", "");
    check(admission.resume.size() == 32 && classroom.admit("あおい", admission.resume).student == admission.student, "Resume tokens are random and stable");
    classroom.connect(admission.student, 0);
    classroom.from_console({{"type", "lesson.start"}}, 0);
    const auto ticked = school.tick(0);
    check(ticked.size() == 1 && ticked[0].first == "c1" && find_type(ticked[0].second, "section"), "Ticking the school runs its classes");

    for (std::size_t i = 1; i < School::max_classes; ++i) school.open("action-game");
    rejects([&] { school.open("action-game"); }, "capacity");
    school.close("c1");
    rejects([&] { school.classroom("c1"); }, "unknown_class");
    rejects([&] { school.resolve(opened.code, 200'000); }, "class_not_found");
    rejects([&] { school.close("c1"); }, "unknown_class");
    check(random_join_code() != random_join_code() && random_token().size() == 32, "Random values");

    // Console guard: direct operation of this machine only.
    const ConsoleRequest direct{true, false, "127.0.0.1:4411", "http://127.0.0.1:4411", "same-origin"};
    check(judge_console(direct, 4411) == ConsoleDecision::allow, "Direct loopback request");
    auto request = direct; request.origin.clear(); request.fetch_site = "none";
    check(judge_console(request, 4411) == ConsoleDecision::allow, "Typing the address into the browser");
    request = direct; request.host = "localhost:4411"; request.origin = "http://localhost:4411";
    check(judge_console(request, 4411) == ConsoleDecision::allow, "localhost name");
    request = direct; request.peer_loopback = false;
    check(judge_console(request, 4411) == ConsoleDecision::not_loopback, "Remote peer");
    request = direct; request.forwarded = true;
    check(judge_console(request, 4411) == ConsoleDecision::forwarded, "Tunnelled request");
    request = direct; request.host = "lesson.example.com";
    check(judge_console(request, 4411) == ConsoleDecision::bad_host, "DNS rebinding");
    request = direct; request.host = "127.0.0.1:4410";
    check(judge_console(request, 4411) == ConsoleDecision::bad_host, "Wrong port in Host");
    request = direct; request.origin = "https://evil.example";
    check(judge_console(request, 4411) == ConsoleDecision::bad_origin, "Foreign origin");
    request = direct; request.origin.clear(); request.fetch_site = "cross-site";
    check(judge_console(request, 4411) == ConsoleDecision::cross_site, "Cross-site navigation");
    check(console_decision_name(ConsoleDecision::forwarded) == "forwarded", "Decision names");

    check(same_token("abc", "abc") && !same_token("abd", "abc") && !same_token("ab", "abc") && !same_token("", ""), "Token comparison; empty never matches");
    const auto path = (std::filesystem::temp_directory_path() / ("odeum-lesson-token-" + random_token())).string();
    const auto token = write_console_token(path);
    std::ifstream file(path); std::string stored; std::getline(file, stored);
    file.close();
    check(token.size() == 64 && stored == token, "Token file holds the token");
    check(write_console_token(path) != token, "Every start issues a new token");
#ifndef _WIN32
    const auto perms = std::filesystem::status(path).permissions();
    check((perms & (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) == std::filesystem::perms::none, "Token file is owner-only");
#endif
    std::filesystem::remove(path);
    bool unreadable = false;
    try { load_plot_file("/nonexistent/plot.json"); } catch (const std::runtime_error&) { unreadable = true; }
    check(unreadable, "A missing plot file is an error, not an empty course");
}); }
