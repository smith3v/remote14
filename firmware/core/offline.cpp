#include "offline.hpp"

namespace remote14 {
bool Offline::post(Input input)
{
    if (count_ == pending_.size()) return false;
    pending_[count_++] = input;
    return true;
}

void Offline::drain(std::uint32_t now_ms)
{
    for (unsigned i = 0; i < count_; ++i) {
        if (apply(pending_[i])) state_.changed_at_ms = now_ms;
    }
    count_ = 0;
}

bool Offline::apply(Input input)
{
    auto &s = state_;
    const auto action = input.action;
    if (s.page == Page::Menu) {
        if (action != Action::Start) return false;
        s.page = Page::Counter;
        return true;
    }
    if (s.page != Page::Counter) {
        if (action == Action::Cancel) {
            s.page = Page::Counter;
        } else if (action == Action::Confirm) {
            const bool restart = s.page == Page::Reset;
            s = {};
            if (restart) s.page = Page::Counter;
        } else {
            return false;
        }
        return true;
    }
    if (action == Action::ToggleLock) {
        s.locked = !s.locked;
        return true;
    }
    if (s.locked) return false;

    auto &total = input.team == Team::Home ? s.home : s.away;
    switch (action) {
    case Action::Add:
        if (total >= max_score) return false;
        s.undo = Undo{input.team, total};
        ++total;
        return true;
    case Action::Subtract:
        if (!total) return false;
        s.undo = Undo{input.team, total};
        --total;
        return true;
    case Action::Undo:
        if (!s.undo) return false;
        (s.undo->team == Team::Home ? s.home : s.away) = s.undo->previous;
        s.undo.reset();
        return true;
    case Action::Reset:
    case Action::Leave:
        s.page = action == Action::Reset ? Page::Reset : Page::Leave;
        return true;
    default:
        return false;
    }
}
} // namespace remote14
