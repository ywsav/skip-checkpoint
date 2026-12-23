// Copyright (C) 2026 ywsav. All rights reserved.
#pragma once
// Skip Checkpoint: the decisions, free of any game or Windows call so they can be tested on their own.
#include <cstdint>
#include <string>

namespace skipcp {

enum class Phase { Idle, Closing, Settling, Verifying };

// What the game looks like right now. Filled in on the script tick.
struct World {
    bool mission = false;     // the game's mission flag
    bool pause_open = false;
    bool busy = false;        // cutscene, fade, character switch or dead
    uint32_t part = 0;        // the mission part last reported to the game, 0: unknown
};

// What the plugin should do after a step.
struct Action {
    bool close_pause = false;
    bool submit_skip = false;
    const char* message = nullptr;  // null: nothing new to say
};

// "F6", "k" or "7" as a Windows key code, 0: not a key this mod knows.
inline uint32_t key_code(const std::string& name) {
    auto up = [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c; };
    if (name.size() == 1) {
        const char c = up(name[0]);
        return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? static_cast<uint32_t>(c) : 0;
    }
    if (name.size() < 2 || name.size() > 3 || up(name[0]) != 'F') return 0;
    int n = 0;
    for (size_t i = 1; i < name.size(); i++) {
        if (name[i] < '0' || name[i] > '9') return 0;
        n = n * 10 + (name[i] - '0');
    }
    return n >= 1 && n <= 24 ? 0x6Fu + static_cast<uint32_t>(n) : 0;
}

class Machine {
public:
    static constexpr uint64_t kConfirmMs = 8000, kSettleMs = 700, kCloseRetryMs = 1000, kCloseGiveUpMs = 60000,
                              kBusyMs = 15000, kVerifyMs = 45000, kCooldownMs = 10000;

    // The row was picked in the pause menu, or the hotkey was pressed.
    const char* select(uint64_t now, bool mission, bool confirm = true) {
        if (phase_ == Phase::Closing || phase_ == Phase::Settling) return "Skip Checkpoint is already on its way";
        if (!mission) return armed_at_ = 0, "Skip Checkpoint only works during a mission";
        if (phase_ == Phase::Verifying || (last_skip_ && now - last_skip_ < kCooldownMs))
            return armed_at_ = 0, "Wait for the last skip to finish first";
        if (confirm && !armed(now)) return armed_at_ = now, "Select it again to skip this checkpoint";
        armed_at_ = 0;
        phase_ = Phase::Closing;
        since_ = now;
        close_tried_ = 0;
        return "Skipping checkpoint...";
    }

    Action step(uint64_t now, const World& w) {
        Action a;
        switch (phase_) {
        case Phase::Idle: break;
        case Phase::Closing:
            if (!w.pause_open) { go(Phase::Settling, now); calm_ = now; break; }
            if (now - since_ > kCloseGiveUpMs) return stop(a, "Skip cancelled: the pause menu stayed open");
            if (!close_tried_ || now - close_tried_ > kCloseRetryMs) close_tried_ = now, a.close_pause = true;
            break;
        case Phase::Settling:
            if (!w.mission) return stop(a, "Skip cancelled: no mission is running");
            if (w.pause_open) return stop(a, "Skip cancelled: the pause menu was opened again");
            if (w.busy) {
                calm_ = now;
                if (now - since_ > kBusyMs) return stop(a, "Skip cancelled: can't skip during a cutscene or switch");
                break;
            }
            if (now - calm_ < kSettleMs) break;
            before_ = w.part;
            last_skip_ = now;
            go(Phase::Verifying, now);
            a.submit_skip = true;  // once: a second request could skip two parts
            break;
        case Phase::Verifying:
            if (w.part && w.part != before_) return stop(a, "Checkpoint skipped");
            if (!w.mission && now - since_ > 5000) return stop(a, "The mission ended");
            if (now - since_ > kVerifyMs) return stop(a, "The game didn't skip. Try again in a different spot");
            break;
        }
        return a;
    }

    void submit_failed() { phase_ = Phase::Idle; last_skip_ = 0; }
    [[nodiscard]] bool armed(uint64_t now) const { return armed_at_ && now - armed_at_ <= kConfirmMs; }
    [[nodiscard]] Phase phase() const { return phase_; }
    [[nodiscard]] uint32_t before() const { return before_; }

private:
    void go(Phase p, uint64_t now) { phase_ = p; since_ = now; }
    Action stop(Action a, const char* why) { phase_ = Phase::Idle; a.message = why; return a; }
    Phase phase_ = Phase::Idle;
    uint64_t armed_at_ = 0, since_ = 0, calm_ = 0, close_tried_ = 0, last_skip_ = 0;
    uint32_t before_ = 0;
};
}  // namespace skipcp
