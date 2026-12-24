// Domain: ai-lesson
#include "struggle.hpp"
#include <algorithm>

namespace odeum::lesson {
StruggleDesk::StruggleDesk(LessonMode mode, PushPolicy policy) : mode_(mode), policy_(policy) {}

void StruggleDesk::configure(std::size_t failure_threshold, int cooldown_seconds) {
    if (failure_threshold < 1 || failure_threshold > 20)
        throw ProtocolError("invalid_message", "failure_threshold must be 1-20");
    if (cooldown_seconds < 15 || cooldown_seconds > 1800)
        throw ProtocolError("invalid_message", "cooldown_seconds must be 15-1800");
    policy_.failure_threshold = failure_threshold;
    policy_.cooldown_seconds = cooldown_seconds;
}

Json StruggleDesk::offer_json(const Offer& offer) {
    return {
        {"id", offer.id},
        {"trigger", offer.trigger},
        {"topic", offer.topic},
        {"prompt", offer.prompt},
        {"choices", Json::array({"hint", "consult", "continue"})}
    };
}

std::optional<Json> StruggleDesk::record_failure(const std::string& student, const std::string& key,
    const std::string& topic, std::vector<std::string> hints, Millis now) {
    mark_resumed(student, now);
    if (mode_ == LessonMode::discussion) return std::nullopt;
    auto& entry = entries_[student];
    const auto count = ++entry.failures[key];
    if (count < policy_.failure_threshold) return std::nullopt;
    const auto prompt = topic + " で " + std::to_string(count) + " 回つまずいています。一緒に確認しますか？";
    return offer_for(student, "test_failures", key, topic, prompt, std::move(hints), now);
}

bool StruggleDesk::record_success(const std::string& student, const std::string& key, Millis now) {
    mark_resumed(student, now);
    const auto found = entries_.find(student);
    if (found == entries_.end()) return false;
    found->second.failures.erase(key);
    if (found->second.active && found->second.active->key == key) {
        found->second.active.reset();
        return true;
    }
    return false;
}

std::optional<Json> StruggleDesk::offer_for(const std::string& student, const std::string& trigger,
    const std::string& key, const std::string& topic, const std::string& prompt,
    std::vector<std::string> hints, Millis now) {
    if (mode_ == LessonMode::discussion) return std::nullopt;
    auto& entry = entries_[student];
    if (entry.active || now < entry.cooldown_until) return std::nullopt;
    Offer offer;
    offer.id = "p" + std::to_string(++next_offer_);
    offer.trigger = trigger;
    offer.key = key;
    offer.topic = topic;
    offer.prompt = prompt;
    offer.hints = std::move(hints);
    offer.hint_index = 0;
    offer.offered_at = now;
    const auto view = offer_json(offer);
    entry.active = std::move(offer);
    ++metrics_.offers_sent;
    return view;
}

StruggleDesk::Response StruggleDesk::respond(const std::string& student, const std::string& offer_id,
    const std::string& choice, Millis now) {
    const auto found = entries_.find(student);
    if (found == entries_.end() || !found->second.active || found->second.active->id != offer_id)
        throw ProtocolError("unknown_offer", "No matching push offer");
    auto& entry = found->second;
    auto& offer = *entry.active;
    Response response;
    response.offer_id = offer.id;
    response.choice = choice;
    response.topic = offer.topic;

    if (choice == "hint") {
        const auto available = std::max<std::size_t>(1, offer.hints.size());
        response.hint_level = offer.hint_index;
        entry.pending_resume_at = now;
        if (offer.hint_index >= available) {
            response.exhausted = true;
            response.needs_followup = true;
            response.notify_teacher = true;
            response.offer_closed = true;
            response.text = "用意したヒントを出し切りました。人間の先生に知らせたので、先生から直接声がかかることがあります。";
            entry.needs_followup = true;
            entry.cooldown_until = now + static_cast<Millis>(policy_.cooldown_seconds) * 1000;
            entry.active.reset();
            ++metrics_.hints_exhausted;
        } else {
            ++metrics_.hint_choices;
            response.text = offer.hints.empty()
                ? "「" + offer.topic + "」について、まずは直前の手順・エラー内容・期待する結果の 3 点を 1 つずつ確認してみましょう。"
                : offer.hints[offer.hint_index];
            ++offer.hint_index;
            response.offer_closed = false;
        }
        return response;
    }
    if (choice == "consult") {
        ++metrics_.consult_choices;
        entry.consult_requested = true;
        entry.needs_followup = true;
        entry.pending_resume_at = now;
        entry.cooldown_until = now + static_cast<Millis>(policy_.cooldown_seconds) * 1000;
        entry.active.reset();
        response.consult_requested = true;
        response.needs_followup = true;
        response.notify_teacher = true;
        response.offer_closed = true;
        response.text = "講師に相談希望を伝えました。先生から声がかかるか、個別メッセージが届きます。待っている間に気づいたことがあればそのまま進めて大丈夫です。";
        return response;
    }
    if (choice == "continue") {
        ++metrics_.continue_choices;
        entry.cooldown_until = now + static_cast<Millis>(policy_.cooldown_seconds) * 1000;
        entry.active.reset();
        response.offer_closed = true;
        response.text = "承知しました。自分のペースで続けてください。必要になったらいつでも「ヒントがほしい」や質問から声をかけられます。";
        return response;
    }
    throw ProtocolError("invalid_message", "Unknown push choice");
}

bool StruggleDesk::record_activity_outcome(const std::string& student, bool missed, Millis) {
    if (mode_ == LessonMode::discussion) return false;
    auto& entry = entries_[student];
    if (!missed) {
        entry.consecutive_misses = 0;
        return false;
    }
    ++entry.consecutive_misses;
    if (entry.consecutive_misses >= 2) {
        entry.needs_followup = true;
        return true;
    }
    return false;
}

bool StruggleDesk::mark_resumed(const std::string& student, Millis now) {
    const auto found = entries_.find(student);
    if (found == entries_.end() || !found->second.pending_resume_at) return false;
    const auto elapsed = std::max<Millis>(0, now - *found->second.pending_resume_at);
    found->second.pending_resume_at.reset();
    metrics_.total_resume_ms += elapsed;
    ++metrics_.resumed_count;
    return true;
}

bool StruggleDesk::clear_offer_for_key(const std::string& student, std::string_view key) {
    const auto found = entries_.find(student);
    if (found == entries_.end() || !found->second.active || found->second.active->key != key) return false;
    found->second.active.reset();
    return true;
}

void StruggleDesk::clear_followup(const std::string& student) {
    const auto found = entries_.find(student);
    if (found == entries_.end()) return;
    found->second.needs_followup = false;
    found->second.consult_requested = false;
}

void StruggleDesk::withdraw(const std::string& student) { entries_.erase(student); }

Json StruggleDesk::active_offer_json(const std::string& student) const {
    const auto found = entries_.find(student);
    if (found == entries_.end() || !found->second.active) return nullptr;
    return offer_json(*found->second.active);
}

Json StruggleDesk::student_state_json(const std::string& student) const {
    const auto found = entries_.find(student);
    if (found == entries_.end()) {
        return {
            {"needs_followup", false},
            {"consult_requested", false},
            {"has_offer", false},
            {"consecutive_misses", 0}
        };
    }
    const auto& entry = found->second;
    return {
        {"needs_followup", entry.needs_followup},
        {"consult_requested", entry.consult_requested},
        {"has_offer", entry.active.has_value()},
        {"consecutive_misses", entry.consecutive_misses}
    };
}

Json StruggleDesk::metrics_json() const {
    const Millis avg_resume_ms = metrics_.resumed_count > 0
        ? metrics_.total_resume_ms / static_cast<Millis>(metrics_.resumed_count) : 0;
    return {
        {"mode", lesson_mode_name(mode_)},
        {"failure_threshold", policy_.failure_threshold},
        {"cooldown_seconds", policy_.cooldown_seconds},
        {"activity_nudge_percent", policy_.activity_nudge_percent},
        {"private_questions", policy_.private_questions},
        {"offers_sent", metrics_.offers_sent},
        {"choices", {
            {"hint", metrics_.hint_choices},
            {"consult", metrics_.consult_choices},
            {"continue", metrics_.continue_choices}
        }},
        {"hints_exhausted", metrics_.hints_exhausted},
        {"resumed_count", metrics_.resumed_count},
        {"avg_resume_ms", avg_resume_ms}
    };
}
}
