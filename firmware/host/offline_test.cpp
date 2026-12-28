#include "offline.hpp"
#include <cstdio>

using namespace remote14;
#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #test); return 1; } } while (0)

int main()
{
    Offline offline;
    std::uint32_t clock = 0;
    auto send = [&](Action action, Team team = Team::Home) {
        if (!offline.post({action, team})) return false;
        offline.drain(++clock);
        return true;
    };
    CHECK(send(Action::Start));
    const auto initial = offline.snapshot();
    CHECK(initial.page == Page::Counter && !initial.home && !initial.away);
    CHECK(send(Action::Subtract));
    CHECK(offline.snapshot().changed_at_ms == 1);

    // Keep every input effective across 1,600 alternating changes.
    for (int batch = 0; batch < 100; ++batch) {
        const auto action = batch % 2 ? Action::Subtract : Action::Add;
        for (int i = 0; i < 16; ++i)
            CHECK(offline.post({action, i % 2 ? Team::Away : Team::Home}));
        CHECK(!offline.post({Action::Reset}));
        offline.drain(++clock);
        const unsigned expected = batch % 2 ? 0 : 8;
        CHECK(offline.snapshot().home == expected && offline.snapshot().away == expected);
    }
    CHECK(initial.home == 0 && initial.away == 0);
    CHECK(send(Action::Subtract, Team::Away) && send(Action::Undo) && send(Action::Undo));
    CHECK(offline.snapshot().home == 0 && offline.snapshot().away == 1 && !offline.snapshot().undo);

    for (unsigned i = 0; i < 99; ++i) CHECK(send(Action::Add));
    const auto at_limit = offline.snapshot();
    CHECK(at_limit.home == 99 && at_limit.away == 1);
    CHECK(send(Action::Add) && offline.snapshot().changed_at_ms == at_limit.changed_at_ms);
    CHECK(send(Action::Undo) && send(Action::Undo));
    CHECK(offline.snapshot().home == 98 && offline.snapshot().away == 1);

    CHECK(send(Action::Add) && send(Action::Subtract, Team::Away));
    const auto at_both_limits = offline.snapshot();
    CHECK(send(Action::Add) && send(Action::Subtract, Team::Away));
    CHECK(offline.snapshot().changed_at_ms == at_both_limits.changed_at_ms);
    CHECK(offline.snapshot().home == 99 && offline.snapshot().away == 0);
    CHECK(send(Action::ToggleLock) && send(Action::Undo) && send(Action::Reset));
    CHECK(offline.snapshot().page == Page::Counter && offline.snapshot().away == 0);
    CHECK(send(Action::ToggleLock));
    CHECK(offline.post({Action::Reset}) && offline.post({Action::Subtract}) && send(Action::Cancel));
    CHECK(send(Action::Leave) && send(Action::Cancel));
    CHECK(send(Action::Undo) && send(Action::Undo));
    CHECK(offline.snapshot().home == 99 && offline.snapshot().away == 1);

    for (unsigned i = 0; i < 100; ++i) CHECK(send(Action::Add, Team::Away));
    CHECK(offline.snapshot().away == 99);
    CHECK(send(Action::Subtract) && send(Action::Undo));
    CHECK(offline.snapshot().home == 99 && offline.snapshot().away == 99);
    CHECK(send(Action::Subtract) && send(Action::Reset) && send(Action::Confirm));
    CHECK(offline.snapshot().page == Page::Counter && !offline.snapshot().undo);
    CHECK(send(Action::Undo) && !offline.snapshot().home && !offline.snapshot().away);
    CHECK(send(Action::Add) && send(Action::Leave) && send(Action::Confirm));
    CHECK(offline.snapshot().page == Page::Menu && !offline.snapshot().undo && !offline.snapshot().home);
}
