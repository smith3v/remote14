#include "widgets.hpp"
#include <cstring>

extern "C" { LV_FONT_DECLARE(remote14_score) }

namespace remote14 {
using namespace widgets;
using namespace dash14;
namespace {
constexpr Rect left{16, 110, 218, 180}, right{246, 110, 218, 180};
constexpr Rect left_minus{16, 302, 218, 60}, right_minus{246, 302, 218, 60};
constexpr Rect back{16, 388, 108, 72}, swap{136, 388, 128, 72}, next{276, 388, 188, 72};
constexpr Rect primary{136, 388, 328, 72};
constexpr Rect cancel_button{16, 302, 214, 72}, confirm_button{250, 302, 214, 72};

const char *caption(Event action)
{
    switch (action) {
    case Event::Start: return "Start match";
    case Event::FinishSet: return "Finish set";
    case Event::NextSet: return "Start next set";
    case Event::FinishMatch: return "Finish match";
    case Event::Swap: return "Switch sides";
    default: return "";
    }
}

bool next_action(const Match &game, Event &event)
{
    for (auto action : {Event::Start, Event::FinishSet, Event::NextSet, Event::FinishMatch}) {
        if (game.allows(action)) {
            event = action;
            return true;
        }
    }
    return false;
}
}

void View::submit_online(MatchCommand command)
{
    if (scanning_) return;
    if (command.op == MatchOp::Heartbeat && power_ == Power::Battery && percent_ <= 100)
        command.battery = int(percent_);
    wifi::Selection selection;
    selection.match = command;
    job_ = wifi::Job::Match;
    scanning_ = scanner_->start(job_, selection, {});
    online_due_ = false;
    if (command.op == MatchOp::Heartbeat) online_contact_at_ = lv_tick_get();
    else online_at_ = lv_tick_get();
    online_command_ = command;
    if (scanning_) results_ = nullptr;
    else {
        online_result_.status = MatchStatus::Retry;
        online_has_result_ = true;
    }
}

bool View::online_writable() const
{
    return !scanning_ && network_ && !online_locked_ && !online_lost_ &&
           !online_result_.pending && online_result_.status == MatchStatus::Ready &&
           online_result_.game.session[0];
}

void View::accept_online()
{
    const auto &updated = results_->match;
    const auto &previous = online_result_.game;
    const bool deliberate_end = updated.released ||
                                updated.game.phase == Phase::Finished;
    const bool ready = updated.status == MatchStatus::Ready;
    if (updated.game.session[0] && ((ready && !previous.session[0]) ||
        online_command_.op == MatchOp::Event || online_command_.op == MatchOp::Claim))
        online_contact_at_ = lv_tick_get();
    if (ready && previous.session[0] && !deliberate_end &&
        (previous.id != updated.game.id || std::strcmp(previous.session, updated.game.session) != 0)) {
        online_lost_ = true;
        online_confirm_ = false;
    }
    if (online_lost_ && !deliberate_end) {
        online_result_.status = updated.status;
        online_result_.pending = updated.pending;
        online_result_.hold = updated.hold;
        online_result_.pending_action = updated.pending_action;
    } else online_result_ = updated;
    if (deliberate_end && ready && !updated.game.session[0]) online_lost_ = false;
    if (online_command_.op != MatchOp::Heartbeat) online_at_ = lv_tick_get();
    online_has_result_ = true;
}

void View::poll_online()
{
    // A scheduled network job must not redraw an active touch target.
    if (pressed_ || (online_result_.game.phase == Phase::Finished && !online_result_.pending)) return;
    const auto elapsed = lv_tick_elaps(online_at_);
    const auto state = online_result_.status;
    const bool presence = online_result_.game.session[0] && !online_lost_ &&
                          state != MatchStatus::NoPairing && state != MatchStatus::Denied;
    if (online_due_) submit_online({MatchOp::Refresh});
    else if (!network_) return;
    else if (presence && lv_tick_elaps(online_contact_at_) >= 15000) submit_online({MatchOp::Heartbeat});
    else if (online_result_.pending) {
        if (online_result_.hold != MatchHold::None || online_lost_) return;
        if ((state == MatchStatus::Retry || state == MatchStatus::NoNetwork) && elapsed >= 5000)
            submit_online({MatchOp::Retry});
        else return;
    } else if (presence || elapsed < 15000 || online_lost_ ||
               state == MatchStatus::NoPairing || state == MatchStatus::Denied) return;
    else submit_online({MatchOp::Refresh});
    draw();
}

bool View::online_tap(int x, int y)
{
    if (!online_) {
        online_ = online_due_ = true;
        online_lost_ = online_locked_ = online_confirm_ = online_has_result_ = false;
        online_result_ = {};
        if (!scanning_) submit_online({MatchOp::Refresh});
        return true;
    }
    if (scanning_ || online_locked_) return false;
    const auto &game = online_result_.game;
    const auto state = online_result_.status;
    const bool writable = online_writable();
    if (online_confirm_) {
        online_confirm_ = false;
        if (!confirm_button.contains(x, y)) return true;
        const auto operation = online_confirmation_.op;
        if ((operation == MatchOp::DiscardHeld && online_result_.hold != MatchHold::None) ||
            (writable && (operation == MatchOp::Release || game.allows(online_confirmation_.event))))
            submit_online(online_confirmation_);
        return true;
    }
    if (back.contains(x, y)) {
        if (writable) {
            online_confirmation_ = {MatchOp::Release};
            online_confirm_ = true;
        } else online_ = false;
        return true;
    }
    if (primary.contains(x, y) && !writable) {
        if (online_result_.hold != MatchHold::None) {
            online_confirmation_ = {MatchOp::DiscardHeld};
            online_confirm_ = true;
        } else if (online_result_.pending) {
            if (!online_lost_) submit_online({MatchOp::Retry});
        } else if (game.id && state == MatchStatus::Ready && !online_lost_ &&
                 game.controller == Controller::Telegram) submit_online({MatchOp::Claim});
        else submit_online({MatchOp::Refresh});
        return true;
    }
    if (!writable) return false;
    if (swap.contains(x, y) && game.allows(Event::Swap)) {
        online_confirmation_ = {MatchOp::Event, Event::Swap};
        online_confirm_ = true;
        return true;
    }
    Event action;
    if (next.contains(x, y) && next_action(game, action)) {
        online_confirmation_ = {MatchOp::Event, action};
        online_confirm_ = true;
        return true;
    }
    const bool on_left = left.contains(x, y) || left_minus.contains(x, y);
    const bool on_right = right.contains(x, y) || right_minus.contains(x, y);
    if (!on_left && !on_right) return false;
    const bool guest = on_left != game.home_left;
    action = left_minus.contains(x, y) || right_minus.contains(x, y) ? Event::Remove : Event::Add;
    if (!game.allows(action, guest)) return false;
    submit_online({MatchOp::Event, action, guest});
    return true;
}

void View::draw_online()
{
    auto *root = lv_screen_active();
    auto text = [&](const char *value, int y, unsigned color = white) {
        return label(root, value, color, LV_FONT_DEFAULT, LV_ALIGN_TOP_MID, 0, y);
    };
    auto button = [&](Rect bounds, const char *name, unsigned color, bool enabled = true) {
        auto *item = tile(bounds, enabled ? color : slate);
        label(item, name, enabled ? (color == slate ? white : night) : muted, LV_FONT_DEFAULT);
        if (enabled) bind(bounds, item, {}, name, false, true);
        return item;
    };
    auto spinner = [](lv_obj_t *parent) {
        auto *indicator = lv_spinner_create(parent);
        lv_obj_set_size(indicator, 22, 22);
        lv_obj_align(indicator, LV_ALIGN_RIGHT_MID, -9, 0);
    };
    const auto &game = online_result_.game;
    const auto state = online_result_.status;
    const bool pending = online_result_.pending;
    const auto hold = online_result_.hold;
    const bool busy = scanning_ && job_ == wifi::Job::Match;
    const bool sending = busy && online_command_.op == MatchOp::Event;
    const bool writable = online_writable();
    const char *status = nullptr;
    if (online_locked_) status = "Touch locked";
    else if (online_lost_) status = pending ? "Control lost - action saved" : "Control lost";
    else if (hold == MatchHold::Rejected) status = "Action rejected - request saved";
    else if (hold == MatchHold::Conflict) status = "Match changed - request saved";
    else if (hold == MatchHold::Denied) status = "Access denied - request saved";
    else if (hold == MatchHold::Pairing) status = "Pairing unavailable - request saved";
    else if (busy) status = sending ? "Waiting for Dash14" : "Contacting Dash14";
    else if (!online_has_result_) status = "Waiting for Wi-Fi";
    else if (state == MatchStatus::NoPairing) status = "Pair in Settings > Dash14";
    else if (!network_ || state == MatchStatus::NoNetwork) status = "Disconnected";
    else if (state == MatchStatus::Retry) status = "Dash14 unavailable";
    else if (state == MatchStatus::Denied) status = "Dash14 denied access";
    else if (state == MatchStatus::Conflict) status = "Control or revision changed";
    else if (state == MatchStatus::Rejected) status = "Action rejected by Dash14";
    else if (state == MatchStatus::Storage) status = "Could not save request";
    else if (game.phase == Phase::Finished) status = "Match finished";
    else if (game.session[0]) status = "You have control";
    else if (game.controller == Controller::Remote)
        status = game.controller_connected ? "Another remote has control" : "Another remote holds control (stale)";
    else if (game.id) status = "Telegram has control";
    else status = "No match. Plan one in Telegram.";
    text(status, 58, mint);
    if (online_confirm_ && !online_locked_) {
        const auto operation = online_confirmation_.op;
        const bool discard = operation == MatchOp::DiscardHeld;
        const char *title = discard ? "Clear saved request?" : operation == MatchOp::Release ?
                            "Return control to Telegram?" : caption(online_confirmation_.event);
        label(root, title, white, &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 165);
        if (discard) {
            text(online_result_.pending_action, 215, mint);
            text("Check the score in Telegram first.", 254, muted);
        }
        button(cancel_button, "Cancel", slate, !scanning_);
        button(confirm_button, discard ? "Clear request" : "Confirm", amber,
               discard ? !scanning_ && hold != MatchHold::None : writable);
        return;
    }
    if (game.id) {
        auto *set = text("", 82);
        if (game.phase == Phase::Planned) lv_label_set_text(set, "Planned");
        else lv_label_set_text_fmt(set, "Set %u   |   Home sets %u   Away sets %u",
                                   game.set, game.home_sets, game.guest_sets);
        auto team = [&](bool on_left, Rect card, Rect minus) {
            const bool guest = on_left != game.home_left;
            const auto color = guest ? amber : mint;
            auto *item = tile(card, color);
            const auto *name = guest ? game.guest : game.home;
            auto *heading = label(item, name[0] ? name : guest ? "Away" : "Home", night,
                                  &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 8);
            lv_label_set_long_mode(heading, LV_LABEL_LONG_DOT);
            lv_obj_set_width(heading, card.w - 24);
            lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
            const unsigned score = guest ? game.guest_score : game.home_score;
            auto *total = label(item, "", night, score > 99 ? &lv_font_montserrat_24 : &remote14_score);
            lv_label_set_text_fmt(total, "%u", score);
            if (writable && game.allows(Event::Add, guest)) bind(card, item, {}, "+1", false, true);
            if (sending && online_command_.event == Event::Add && online_command_.guest == guest)
                spinner(item);
            const bool sending_minus = sending && online_command_.event == Event::Remove &&
                                       online_command_.guest == guest;
            if ((writable && game.allows(Event::Remove, guest)) || sending_minus) {
                auto *control = button(minus, "-1", slate, !sending_minus);
                if (sending_minus) spinner(control);
            }
        };
        team(true, left, left_minus);
        team(false, right, right_minus);
    }

    if (online_locked_) return;
    if (pending && !busy) {
        text("One request saved", 302, amber);
        if (hold != MatchHold::None) button(primary, "Review saved request", amber);
        else button(primary, "Retry saved request", amber, network_ && !online_lost_);
    } else if (writable || sending) {
        if (game.allows(Event::Swap))
            button(swap, "Switch sides", slate, writable);
        Event action;
        if (next_action(game, action)) button(next, caption(action), mint, writable);
        if (sending && online_command_.event == Event::Swap) {
            auto *item = tile(swap, slate);
            spinner(item);
        } else if (sending && online_command_.event != Event::Add && online_command_.event != Event::Remove) {
            auto *item = tile(next, slate);
            spinner(item);
        }
    } else if (!busy && !online_lost_ && game.phase != Phase::Finished) {
        if (game.id && network_ && state == MatchStatus::Ready && game.controller == Controller::Telegram)
            button(primary, "Take control", mint);
        else if (state != MatchStatus::NoPairing)
            button(primary, "Refresh", slate);
    }
    if (!busy) button(back, writable ? "Release" : "Back", slate);
}
}
