#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace remote14 {
enum class Team { Home, Away };
enum class Action { Start, Add, Subtract, Undo, Reset, Leave, Cancel, Confirm, ToggleLock };
enum class Page { Menu, Counter, Reset, Leave };

struct Input {
    Action action;
    Team team = Team::Home;
};

inline constexpr unsigned max_score = 99;

struct Undo {
    Team team;
    unsigned previous;
};

struct Snapshot {
    Page page = Page::Menu;
    unsigned home = 0;
    unsigned away = 0;
    bool locked = false;
    std::optional<Undo> undo;
    std::uint32_t changed_at_ms = 0;
};

// One event-loop owner. Workers must marshal inputs onto that loop.
class Offline {
public:
    bool post(Input input);
    void drain(std::uint32_t now_ms);
    Snapshot snapshot() const { return state_; }

private:
    bool apply(Input input);
    Snapshot state_;
    std::array<Input, 16> pending_{};
    unsigned count_ = 0;
};
} // namespace remote14
