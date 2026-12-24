// Domain: ai-lesson
#include "lesson_fixture.hpp"
#include "assets.hpp"
#include "classroom.hpp"
#include "prep_sheet.hpp"
#include "school.hpp"
#include "timeline.hpp"
#include "zip.hpp"
#include <map>
using namespace odeum;
using namespace odeum::lesson;

namespace {
Json minimal_doc() {
    return {
        {"id", "struggle-demo"},
        {"title", "つまずき検知テスト"},
        {"minutes", 20},
        {"sections", Json::array({
            {
                {"id", "s1"},
                {"title", "セクション 1"},
                {"minutes", 10},
                {"points", {"要点 1"}},
                {"keywords", {"ヒットストップ", "テスト"}},
                {"share_questions", true},
                {"activity", {
                    {"id", "q1"},
                    {"kind", "choice"},
                    {"prompt", "正しい選択肢はどれか"},
                    {"choices", {"A", "B"}},
                    {"correct", {0}},
                    {"explanation", "A が正しい理由"},
                    {"hints", {"ヒント 1: まず定義を見る", "ヒント 2: A の条件を確かめる"}},
                    {"seconds", 60}
                }},
                {"assignment", {
                    {"id", "a1"},
                    {"title", "実装課題"},
                    {"minutes", 5},
                    {"stall_seconds", 60},
                    {"steps", Json::array({
                        {
                            {"id", "step1"},
                            {"label", "テストを通す"},
                            {"hints", {"課題ヒント 1", "課題ヒント 2"}}
                        }
                    })}
                }}
            },
            {
                {"id", "s2"},
                {"title", "セクション 2"},
                {"minutes", 10},
                {"points", {"要点 2"}},
                {"keywords", {"ヒットストップ"}},
                {"activity", {
                    {"id", "q2"},
                    {"kind", "choice"},
                    {"prompt", "2 問目の問い"},
                    {"choices", {"X", "Y"}},
                    {"correct", {1}},
                    {"seconds", 60}
                }}
            }
        })},
        {"faq", Json::array({
            {{"keywords", {"ヒットストップ", "理由"}}, {"answer", "用意した答えです。"}}
        })}
    };
}

struct Room {
    Classroom classroom;
    Millis now = 0;
    int tokens = 0;
    explicit Room(Plot plot)
        : classroom(std::move(plot), std::shared_ptr<const LessonModel>(make_provisional_model()),
            [this] { return "tok" + std::to_string(++tokens); }) {}
    std::string join(const std::string& name) {
        const auto admission = classroom.admit(name, "");
        classroom.connect(admission.student, now);
        return admission.student;
    }
    Outbox say(const std::string& student, Json message) { return classroom.from_student(student, message, now); }
    Outbox tool(const std::string& student, Json message) { return classroom.from_tool(student, message, now); }
    Outbox console(Json message) { return classroom.from_console(message, now); }
    Outbox advance(Millis by) { now += by; return classroom.tick(now); }
    Json student_snap(const std::string& id) {
        const auto snapshot = classroom.console_snapshot(now);
        for (const auto& entry : snapshot.at("students"))
            if (entry.at("id") == id) return entry;
        throw std::runtime_error("Student not in snapshot");
    }
};

bool has_everyone(const Outbox& out, std::string_view type) {
    for (const auto& m : out)
        if (m.audience == Audience::everyone && m.body.value("type", std::string()) == type) return true;
    return false;
}
}

int main() { return run([] {
    // ---- 1. Plot parsing: mode, push policy, activity hints, defaults & backward compatibility ----
    {
        for (const auto& plot : builtin_plots()) {
            if (plot.id == "action-game" || plot.id == "action-lab" || plot.id == "fair-combat") {
                check(plot.mode == LessonMode::exercise && plot.push.failure_threshold == 2
                    && plot.push.activity_nudge_percent == 50 && plot.push.cooldown_seconds == 120
                    && !plot.push.private_questions, "Legacy Ergo courses default to exercise mode and standard push policy");
            }
        }
        auto doc = minimal_doc();
        doc["mode"] = "discussion";
        doc["push"] = {{"failure_threshold", 3}, {"activity_nudge_percent", 70}, {"cooldown_seconds", 60}, {"private_questions", true}};
        const auto parsed = parse_plot(doc);
        check(parsed.mode == LessonMode::discussion && lesson_mode_name(parsed.mode) == "discussion", "Discussion mode parsed");
        check(parsed.push.failure_threshold == 3 && parsed.push.activity_nudge_percent == 70
            && parsed.push.cooldown_seconds == 60 && parsed.push.private_questions, "Push policy parsed");
        check(find_activity(parsed, "q1")->hints.size() == 2, "Activity hints parsed");

        // Validation errors
        auto bad = minimal_doc(); bad["mode"] = "lecture";
        rejects([&] { parse_plot(bad); }, "invalid_plot");
        bad = minimal_doc(); bad["push"] = {{"failure_threshold", 0}};
        rejects([&] { parse_plot(bad); }, "invalid_plot");
        bad = minimal_doc(); bad["push"] = {{"failure_threshold", 21}};
        rejects([&] { parse_plot(bad); }, "invalid_plot");
        bad = minimal_doc(); bad["push"] = {{"activity_nudge_percent", 5}};
        rejects([&] { parse_plot(bad); }, "invalid_plot");
        bad = minimal_doc(); bad["push"] = {{"cooldown_seconds", 10}};
        rejects([&] { parse_plot(bad); }, "invalid_plot");
        bad = minimal_doc(); bad["sections"][0]["activity"]["hints"] = {"1", "2", "3", "4", "5", "6"};
        rejects([&] { parse_plot(bad); }, "invalid_plot");

        // Prep sheet must never leak activity.hints, model_answer, or explanation.
        const auto model = make_provisional_model();
        const auto sheet = build_prep_sheet(parsed, build_timeline(parsed, *model));
        const auto pptx = write_pptx(sheet);
        check(pptx.find("ヒント 1: まず定義を見る") == std::string::npos
            && pptx.find("ヒント 2: A の条件を確かめる") == std::string::npos
            && pptx.find("A が正しい理由") == std::string::npos,
            "Prep sheet never leaks activity hints or explanation");
    }

    // ---- 2. Exercise mode: repeated failures -> private push.offer, success resets ----
    {
        Room room(parse_plot(minimal_doc()));
        const auto aoi = room.join("あおい"), haruto = room.join("はると");
        room.console({{"type", "assignment.assign"}, {"id", "a1"}});

        // Standalone test failures: 1st failure quiet, 2nd triggers private offer to aoi only.
        auto out = room.tool(aoi, {{"status", "failed"}, {"test", "JumpTest.CanJump"}});
        check(!find_type(out, "push.offer"), "Single failure does not trigger offer at threshold 2");
        out = room.tool(aoi, {{"status", "failed"}, {"test", "JumpTest.CanJump"}});
        const auto offer_msg = find_type(out, "push.offer", aoi);
        check(offer_msg && offer_msg->audience == Audience::student && !has_everyone(out, "push.offer")
            && !find_type(out, "push.offer", haruto), "Second failure sends private push.offer only to that student");
        const auto offer = offer_msg->body.at("offer");
        check(offer.at("id") == "p1" && offer.at("trigger") == "test_failures"
            && offer.at("choices") == Json::array({"hint", "consult", "continue"}), "Offer payload has id, trigger, and 3 choices");

        // Reconnect welcome restores active push_offer and lesson.mode.
        const auto welcome = room.classroom.connect(aoi, room.now);
        check(welcome[0].body.at("lesson").at("mode") == "exercise", "Welcome carries lesson mode");
        check(welcome[0].body.at("state").at("push_offer").at("id") == "p1", "Reconnect restores active push_offer");
        room.classroom.disconnect(aoi, room.now);

        // Passing clears the offer and resets failure count.
        out = room.tool(aoi, {{"status", "passed"}, {"test", "JumpTest.CanJump"}});
        check(find_type(out, "push.clear", aoi) != nullptr, "Passing clears active offer for that test");
        out = room.tool(aoi, {{"status", "failed"}, {"test", "JumpTest.CanJump"}});
        check(!find_type(out, "push.offer"), "Failure count was reset by pass");

        // Invalid test name or status is rejected.
        rejects([&] { room.tool(aoi, {{"status", "failed"}, {"test", "<script>alert(1)</script>"}}); }, "invalid_request");
        rejects([&] { room.tool(aoi, {{"status", "broken"}, {"test", "ok"}}); }, "invalid_request");

        // Assignment step failure -> progressive hints -> exhaustion escalation -> teacher clears followup.
        room.tool(haruto, {{"status", "failed"}, {"assignment_id", "a1"}, {"step", 0}});
        out = room.tool(haruto, {{"status", "failed"}, {"assignment_id", "a1"}, {"step", 0}});
        const auto p2 = find_type(out, "push.offer", haruto)->body.at("offer").at("id").get<std::string>();

        // Lock haruto out: push.respond must still work during lockout.
        room.console({{"type", "student.lock"}, {"student", haruto}, {"seconds", 60}});
        room.now += 1000;
        out = room.say(haruto, {{"type", "push.respond"}, {"id", p2}, {"choice", "hint"}});
        check(find_type(out, "push.ack", haruto)->body.at("text") == "課題ヒント 1"
            && find_type(out, "push.ack", haruto)->body.at("closed") == false
            && !has_everyone(out, "push.ack") && !find_type(out, "attention"),
            "1st hint delivered privately during lockout");

        // Student acts 4000ms later -> resume time recorded!
        room.now += 4000;
        room.tool(haruto, {{"status", "failed"}, {"assignment_id", "a1"}, {"step", 0}});
        auto metrics = room.classroom.console_snapshot(room.now).at("push");
        check(metrics.at("resumed_count") == 1 && metrics.at("avg_resume_ms") == 4000, "Resume latency measured after hint");

        // 2nd hint, then 3rd click exhausts hints and notifies teacher.
        out = room.say(haruto, {{"type", "push.respond"}, {"id", p2}, {"choice", "hint"}});
        check(find_type(out, "push.ack", haruto)->body.at("text") == "課題ヒント 2"
            && find_type(out, "push.ack", haruto)->body.at("exhausted") == false, "2nd progressive hint");
        out = room.say(haruto, {{"type", "push.respond"}, {"id", p2}, {"choice", "hint"}});
        check(find_type(out, "push.ack", haruto)->body.at("exhausted") == true
            && find_type(out, "push.ack", haruto)->body.at("closed") == true, "Exhausted closes offer");
        check(find_type(out, "attention") && find_type(out, "attention")->body.at("reason") == "push_hints_exhausted",
            "Exhausted hints escalate to console");
        check(room.student_snap(haruto).at("followup").at("needs_followup") == true, "Followup flag set");
        room.console({{"type", "student.tell"}, {"student", haruto}, {"text", "一緒に見よう"}});
        check(room.student_snap(haruto).at("followup").at("needs_followup") == false, "student.tell clears followup");

        // Done: true also resets step failures and marks resumed.
        room.now += 6000;
        room.tool(haruto, {{"assignment_id", "a1"}, {"step", 0}, {"done", true}});
        metrics = room.classroom.console_snapshot(room.now).at("push");
        check(metrics.at("resumed_count") == 2 && metrics.at("avg_resume_ms") == 5000, "Average resume latency updated");
    }

    // ---- 3. 3-choice consult & continue (cooldown) + push.config ----
    {
        Room room(parse_plot(minimal_doc()));
        const auto aoi = room.join("あおい"), riku = room.join("りく");

        // Change threshold to 1 and cooldown to 30s at runtime.
        room.console({{"type", "push.config"}, {"failure_threshold", 1}, {"cooldown_seconds", 30}});
        auto out = room.tool(aoi, {{"status", "failed"}, {"test", "T1"}});
        const auto pid = find_type(out, "push.offer", aoi)->body.at("offer").at("id").get<std::string>();
        out = room.say(aoi, {{"type", "push.respond"}, {"id", pid}, {"choice", "continue"}});
        check(find_type(out, "push.ack", aoi)->body.at("closed") == true && !find_type(out, "attention"),
            "continue closes quietly without notifying console");

        // Inside cooldown (10s < 30s): re-offer suppressed.
        room.now += 10'000;
        out = room.tool(aoi, {{"status", "failed"}, {"test", "T1"}});
        check(!find_type(out, "push.offer"), "Cooldown suppresses re-offer");

        // After cooldown (30s): re-offer fires again.
        room.now += 25'000;
        out = room.tool(aoi, {{"status", "failed"}, {"test", "T1"}});
        const auto pid2 = find_type(out, "push.offer", aoi)->body.at("offer").at("id").get<std::string>();
        out = room.say(aoi, {{"type", "push.respond"}, {"id", pid2}, {"choice", "consult"}});
        check(find_type(out, "push.ack", aoi)->body.at("closed") == true && !has_everyone(out, "push.ack"),
            "consult responds privately");
        check(find_type(out, "attention") && find_type(out, "attention")->body.at("reason") == "push_consult_requested",
            "consult notifies console");
        check(room.student_snap(aoi).at("followup").at("consult_requested") == true
            && room.student_snap(aoi).at("followup").at("needs_followup") == true, "Consult & followup flags set");

        const auto metrics = room.classroom.console_snapshot(room.now).at("push");
        check(metrics.at("offers_sent") == 2 && metrics.at("choices").at("continue") == 1
            && metrics.at("choices").at("consult") == 1 && metrics.at("failure_threshold") == 1,
            "Metrics track offer count and choice breakdown");

        // Ejecting a student removes their struggle state cleanly.
        room.console({{"type", "student.eject"}, {"student", riku}});
        check(room.student_snap(riku).at("followup").at("needs_followup") == false, "Ejected student has no residual followup");
    }

    // ---- 4. Activity unanswered nudge, activity.stuck (individual + class_hint), repeated misses, question.unresolved ----
    {
        Room room(parse_plot(minimal_doc()));
        const auto s1 = room.join("一"), s2 = room.join("二"), s3 = room.join("三"), s4 = room.join("四");
        room.console({{"type", "activity.open"}, {"id", "q1"}});

        // activity.stuck: progressive hints, and >=3 & >=40% triggers class_hint once.
        auto out = room.say(s1, {{"type", "activity.stuck"}, {"activity_id", "q1"}});
        check(find_type(out, "hint", s1)->body.at("text") == "ヒント 1: まず定義を見る", "1st activity hint");
        out = room.say(s1, {{"type", "activity.stuck"}, {"activity_id", "q1"}});
        check(find_type(out, "hint", s1)->body.at("text") == "ヒント 2: A の条件を確かめる", "2nd activity hint");
        out = room.say(s1, {{"type", "activity.stuck"}, {"activity_id", "q1"}});
        check(find_type(out, "hint", s1)->body.at("kind") == "escalate"
            && find_type(out, "attention")->body.at("reason") == "push_hints_exhausted", "Activity hints exhausted escalates");

        room.say(s2, {{"type", "activity.stuck"}, {"activity_id", "q1"}});
        out = room.say(s3, {{"type", "activity.stuck"}, {"activity_id", "q1"}}); // 3/4 = 75% >= 40%
        check(has_everyone(out, "hint") && find_type(out, "hint")->body.at("kind") == "class_hint",
            "3+ and 40%+ stuck triggers class_hint once");
        out = room.say(s4, {{"type", "activity.stuck"}, {"activity_id", "q1"}});
        check(!has_everyone(out, "hint") && find_type(out, "hint", s4)->body.at("kind") == "hint",
            "class_hint is sent only once per activity");

        // Halfway through activity (60s * 50% = 30s): unanswered students get activity_unanswered push.offer.
        room.say(s1, {{"type", "answer"}, {"activity_id", "q1"}, {"choices", {0}}}); // s1 answers correctly
        room.say(s2, {{"type", "answer"}, {"activity_id", "q1"}, {"choices", {1}}}); // s2 answers wrong
        out = room.advance(30'000);
        check(!find_type(out, "push.offer", s1) && !find_type(out, "push.offer", s2)
            && find_type(out, "push.offer", s3) && find_type(out, "push.offer", s4),
            "Unanswered students get activity_unanswered offer at 50% time");
        check(find_type(out, "push.offer", s3)->body.at("offer").at("trigger") == "activity_unanswered", "Trigger is activity_unanswered");

        // Reveal q1: s2 (wrong) gets activity_missed offer; s1 (correct) does not.
        out = room.console({{"type", "activity.reveal"}});
        check(!find_type(out, "push.offer", s1) && find_type(out, "push.offer", s2)
            && find_type(out, "push.offer", s2)->body.at("offer").at("trigger") == "activity_missed",
            "Wrong answer gets activity_missed offer");

        // Open and reveal q2: s1 answers correctly; s2 misses 2nd activity in a row -> repeated_activity_misses attention!
        room.console({{"type", "activity.open"}, {"id", "q2"}});
        room.say(s1, {{"type", "answer"}, {"activity_id", "q2"}, {"choices", {1}}});
        out = room.console({{"type", "activity.reveal"}});
        bool s2_repeated = false;
        for (const auto& m : out)
            if (m.body.value("type", std::string()) == "attention"
                && m.body.value("student", std::string()) == s2
                && m.body.value("reason", std::string()) == "repeated_activity_misses")
                s2_repeated = true;
        check(s2_repeated && room.student_snap(s2).at("followup").at("needs_followup") == true,
            "2 consecutive activity misses trigger repeated_activity_misses");

        // question.unresolved triggers supplementary push.offer in exercise mode; questions.answer clears followup.
        out = room.say(s1, {{"type", "question"}, {"text", "ヒットストップの理由を教えてください"}});
        const auto qid = find_type(out, "question.status", s1)->body.at("question").at("id").get<std::string>();
        out = room.say(s1, {{"type", "question.unresolved"}, {"id", qid}});
        check(find_type(out, "push.offer", s1) && find_type(out, "push.offer", s1)->body.at("offer").at("trigger") == "question_unresolved",
            "question.unresolved offers private push in exercise mode");
        const auto qp = find_type(out, "push.offer", s1)->body.at("offer").at("id").get<std::string>();
        room.say(s1, {{"type", "push.respond"}, {"id", qp}, {"choice", "consult"}});
        check(room.student_snap(s1).at("followup").at("consult_requested") == true, "Consult flag set before teacher answer");
        room.console({{"type", "questions.answer"}, {"id", qid}, {"text", "重みを伝えるためです"}});
        check(room.student_snap(s1).at("followup").at("consult_requested") == false
            && room.student_snap(s1).at("followup").at("needs_followup") == false,
            "questions.answer clears followup flags");
    }

    // ---- 5. Discussion mode hard invariant & private_questions suppression ----
    {
        School school({parse_plot(minimal_doc())}, std::shared_ptr<const LessonModel>(make_provisional_model()), 60);
        const auto opened = school.open("struggle-demo", LessonMode::discussion);
        auto& room = school.classroom(opened.id);
        check(room.plot().mode == LessonMode::discussion, "School::open mode override works");
        check(school.catalog().at("classes")[0].at("mode") == "discussion", "Catalog reports class mode");

        const auto aoi = room.admit("あおい", "").student;
        auto welcome = room.connect(aoi, 0);
        check(welcome[0].body.at("lesson").at("mode") == "discussion", "Welcome reports discussion mode");
        check(room.console_snapshot(0).at("class").at("mode") == "discussion", "Snapshot reports discussion mode");

        // Repeated failures -> NO push.offer.
        for (int i = 0; i < 5; ++i) {
            auto out = room.from_tool(aoi, {{"status", "failed"}, {"test", "Playtest"}} , i * 1000);
            check(!find_type(out, "push.offer"), "Discussion mode never emits push.offer on test failures");
        }

        // Unanswered activity & reveal miss -> NO push.offer and NO repeated_activity_misses.
        room.from_console({{"type", "activity.open"}, {"id", "q1"}}, 10'000);
        auto out = room.tick(50'000);
        check(!find_type(out, "push.offer"), "Discussion mode never emits activity_unanswered push");
        out = room.from_console({{"type", "activity.reveal"}}, 60'000);
        check(!find_type(out, "push.offer") && !find_type(out, "attention"), "Discussion mode never emits activity_missed push");
        room.from_console({{"type", "activity.open"}, {"id", "q2"}}, 70'000);
        out = room.from_console({{"type", "activity.reveal"}}, 80'000);
        check(!find_type(out, "push.offer") && !find_type(out, "attention"), "Discussion mode never emits repeated_activity_misses");

        // Assignment start_nudge & stall -> NO auto intervention, but explicit help still works.
        room.from_console({{"type", "assignment.assign"}, {"id", "a1"}}, 100'000);
        out = room.tick(300'000);
        check(!find_type(out, "hint"), "Discussion mode suppresses automatic assignment nudge/stall hints");
        out = room.from_student(aoi, {{"type", "help"}}, 305'000);
        check(find_type(out, "hint", aoi) != nullptr, "Explicit help still works in discussion mode");

        // question.unresolved -> NO push.offer in discussion mode.
        out = room.from_student(aoi, {{"type", "question"}, {"text", "ヒットストップの理由はどうして大切なんですか？"}}, 310'000);
        const auto qid = find_type(out, "question.status", aoi)->body.at("question").at("id").get<std::string>();
        out = room.from_student(aoi, {{"type", "question.unresolved"}, {"id", qid}}, 315'000);
        check(!find_type(out, "push.offer"), "Discussion mode suppresses question_unresolved push");

        // Automatic timeline questions.share is suppressed in discussion mode.
        auto doc = minimal_doc();
        doc["mode"] = "discussion";
        Room disc(parse_plot(doc));
        const auto s1 = disc.join("ゆい");
        disc.console({{"type", "lesson.start"}});
        disc.advance(0);
        disc.say(s1, {{"type", "question"}, {"text", "ヒットストップの理由はどうしてゲームの気持ちよさにつながるんですか？"}});
        bool shared_auto = false;
        for (Millis t = 0; t <= 12 * 60'000; t += 1000) {
            if (find_type(disc.advance(1000), "question.shared")) shared_auto = true;
        }
        check(!shared_auto, "Discussion mode suppresses automatic timeline questions.share");

        // private_questions=true also suppresses automatic timeline questions.share even in exercise mode.
        auto priv = minimal_doc();
        priv["push"] = {{"private_questions", true}};
        Room priv_room(parse_plot(priv));
        const auto p1 = priv_room.join("れん");
        priv_room.console({{"type", "lesson.start"}});
        priv_room.advance(0);
        priv_room.say(p1, {{"type", "question"}, {"text", "ヒットストップの理由はどうしてゲームの気持ちよさにつながるんですか？"}});
        shared_auto = false;
        for (Millis t = 0; t <= 12 * 60'000; t += 1000) {
            if (find_type(priv_room.advance(1000), "question.shared")) shared_auto = true;
        }
        check(!shared_auto, "private_questions=true suppresses automatic timeline questions.share");
    }
}); }
