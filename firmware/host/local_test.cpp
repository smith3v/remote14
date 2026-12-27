#include "local.hpp"
#include <cstdio>

using namespace remote14;
#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #test); return 1; } } while (0)

int main()
{
    Local local;
    std::uint32_t clock = 0;
    auto send = [&](Action action, Team team = Team::Home) {
        if (!local.post({action, team})) return false;
        local.drain(++clock);
        return true;
    };
    CHECK(send(Action::Start));
    const auto initial = local.snapshot();
    CHECK(initial.page == Page::Counter && !initial.home && !initial.away);
    CHECK(send(Action::Subtract));
    CHECK(local.snapshot().changed_at_ms == 1);
    for (int batch = 0; batch < 100; ++batch) {
        for (int i = 0; i < 16; ++i)
            CHECK(local.post({Action::Add, i % 2 ? Team::Away : Team::Home}));
        CHECK(!local.post({Action::Reset}));
        local.drain(++clock);
    }
    CHECK(initial.home == 0 && initial.away == 0);
    CHECK(local.snapshot().home == 800 && local.snapshot().away == 800);
    CHECK(send(Action::Undo) && send(Action::Undo));
    CHECK(local.snapshot().home == 800 && local.snapshot().away == 799);
    CHECK(send(Action::Subtract) && send(Action::Add) && send(Action::Subtract, Team::Away));
    CHECK(local.snapshot().home == 800 && local.snapshot().away == 798 && !local.snapshot().undo);
    CHECK(send(Action::ToggleLock) && send(Action::Add) && send(Action::Reset));
    CHECK(local.snapshot().page == Page::Counter && local.snapshot().home == 800);
    CHECK(send(Action::ToggleLock));
    CHECK(local.post({Action::Reset}) && local.post({Action::Add}) && send(Action::Cancel));
    CHECK(local.snapshot().home == 800 && local.snapshot().away == 798);
    CHECK(send(Action::Reset) && send(Action::Confirm));
    CHECK(local.snapshot().page == Page::Counter && !local.snapshot().home && !local.snapshot().away);
    CHECK(send(Action::Add) && send(Action::Leave) && send(Action::Cancel));
    CHECK(local.snapshot().undo == Team::Home);
    CHECK(send(Action::Leave) && send(Action::Confirm));
    CHECK(local.snapshot().page == Page::Menu && !local.snapshot().undo && !local.snapshot().home);
}
