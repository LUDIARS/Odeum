// Domain: ai-lesson
#pragma once
#include "plot.hpp"
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace odeum::lesson {
// Tracks individual student struggle signals (repeated test/step failures, unanswered or missed
// activities, unresolved questions) and manages private 3-choice push offers ("hint", "consult",
// "continue") plus post-support resume latency metrics. Pure domain class: no I/O, clock injected.
//
// Hard invariant: when mode == LessonMode::discussion, no automatic struggle detection or
// automatic push.offer is ever emitted.
class StruggleDesk {
public:
    struct Offer {
        std::string id;
        std::string trigger;   // "test_failures" | "activity_unanswered" | "activity_missed" | "question_unresolved"
        std::string key;
        std::string topic;
        std::string prompt;
        std::vector<std::string> hints;
        std::size_t hint_index = 0;
        Millis offered_at = 0;
    };
    struct Response {
        std::string offer_id;
        std::string choice;       // "hint" | "consult" | "continue"
        std::string topic;
        std::string text;
        std::size_t hint_level = 0;
        bool exhausted = false;
        bool consult_requested = false;
        bool needs_followup = false;
        bool notify_teacher = false;
        bool offer_closed = false;
    };

    StruggleDesk(LessonMode mode, PushPolicy policy);

    LessonMode mode() const { return mode_; }
    const PushPolicy& policy() const { return policy_; }
    void configure(std::size_t failure_threshold, int cooldown_seconds);

    // Records a test/step failure. Returns a push.offer JSON when failure_threshold is reached
    // (only in exercise mode, outside cooldown, and with no active offer for the student).
    std::optional<Json> record_failure(const std::string& student, const std::string& key,
        const std::string& topic, std::vector<std::string> hints, Millis now);
    // Resets the failure count for `key` and marks resumed. Returns true if an active offer for `key` was cleared.
    bool record_success(const std::string& student, const std::string& key, Millis now);
    // Generic private offer (activity_unanswered, activity_missed, question_unresolved).
    // Returns std::nullopt in discussion mode, during cooldown, or when an offer is already active.
    std::optional<Json> offer_for(const std::string& student, const std::string& trigger,
        const std::string& key, const std::string& topic, const std::string& prompt,
        std::vector<std::string> hints, Millis now);
    // Handles a student's 3-choice response ("hint" | "consult" | "continue").
    // Throws ProtocolError("unknown_offer") or ProtocolError("invalid_message").
    Response respond(const std::string& student, const std::string& offer_id, const std::string& choice, Millis now);
    // Tracks consecutive missed/unanswered activities. Returns true when 2+ consecutive misses
    // trigger needs_followup (exercise mode only). Resets on non-missed outcome.
    bool record_activity_outcome(const std::string& student, bool missed, Millis now);
    // Records elapsed time from the last support response (hint / consult) to the next student action.
    bool mark_resumed(const std::string& student, Millis now);
    // Clears an active offer if its key matches `key`. Returns true if cleared.
    bool clear_offer_for_key(const std::string& student, std::string_view key);
    void clear_followup(const std::string& student);
    void withdraw(const std::string& student);

    Json active_offer_json(const std::string& student) const;
    Json student_state_json(const std::string& student) const;
    Json metrics_json() const;

private:
    struct Entry {
        std::map<std::string, std::size_t> failures;
        std::optional<Offer> active;
        Millis cooldown_until = 0;
        std::optional<Millis> pending_resume_at;
        std::size_t consecutive_misses = 0;
        bool needs_followup = false;
        bool consult_requested = false;
    };
    struct Metrics {
        std::size_t offers_sent = 0;
        std::size_t hint_choices = 0;
        std::size_t consult_choices = 0;
        std::size_t continue_choices = 0;
        std::size_t hints_exhausted = 0;
        std::size_t resumed_count = 0;
        Millis total_resume_ms = 0;
    };

    LessonMode mode_;
    PushPolicy policy_;
    std::map<std::string, Entry> entries_;
    std::size_t next_offer_ = 0;
    Metrics metrics_;

    static Json offer_json(const Offer& offer);
};
}
