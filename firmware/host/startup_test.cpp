#include "startup.hpp"
#include <algorithm>
#include <cstdio>
#include <vector>

using remote14::start_peripherals;
#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #test); return 1; } } while (0)

namespace {
enum Action { Read, Write, Qspi, Wait, Display, Touch };
struct Step {
    Action action;
    int reg = 0, value = 0;
    bool operator==(const Step &other) const
    {
        return action == other.action && reg == other.reg && value == other.value;
    }
};

struct Fake {
    uint8_t regs[256]{};
    std::vector<Step> trace;
    unsigned fail_at = 0, corrupt_at = 0;
    int bad_reg = -1, want = -1, got = -1;

    explicit Fake(uint8_t rails)
    {
        regs[3] = 0x4a;
        regs[0x90] = rails;
        regs[0x94] = 0xbc; // Reserved upper bits set, initially 3300 mV.
    }
    bool record(Step step)
    {
        trace.push_back(step);
        return trace.size() != fail_at;
    }
    bool read(uint8_t reg, uint8_t &value)
    {
        value = regs[reg];
        if (!record({Read, reg, value})) return false;
        if (trace.size() == corrupt_at) value ^= 1;
        return true;
    }
    bool write(uint8_t reg, uint8_t value)
    {
        if (!record({Write, reg, value})) return false;
        regs[reg] = value;
        return true;
    }
    void mismatch(uint8_t reg, uint8_t expected, uint8_t actual)
    {
        bad_reg = reg;
        want = expected;
        got = actual;
    }
    bool configure_qspi() { return record({Qspi}); }
    void delay_ms(unsigned ms) { record({Wait, 0, int(ms)}); }
    bool start_display() { return record({Display}); }
    bool start_touch() { return record({Touch}); }
};
}

int main()
{
    for (int rails : {0, 0xff, 0xa2, 0x55}) {
        const int on = rails | 4, off = rails & ~4;
        const std::vector<Step> expected{
            {Read, 3, 0x4a}, {Qspi}, {Read, 0x90, rails}, {Read, 0x94, 0xbc},
            {Write, 0x94, 0xb9}, {Read, 0x94, 0xb9},
            {Write, 0x90, on}, {Read, 0x90, on}, {Wait, 0, 100},
            {Write, 0x90, off}, {Read, 0x90, off}, {Wait, 0, 100},
            {Write, 0x90, on}, {Read, 0x90, on}, {Wait, 0, 100},
            {Display}, {Touch}
        };
        Fake good(rails);
        CHECK(start_peripherals(good));
        CHECK(good.trace == expected);
        CHECK(good.bad_reg == -1);

        // Every failed operation must be the last one attempted.
        for (unsigned i = 0; i < expected.size(); ++i) {
            const auto &step = expected[i];
            if (step.action == Wait) continue;
            Fake failed(rails);
            failed.fail_at = i + 1;
            CHECK(!start_peripherals(failed));
            CHECK(failed.trace.size() == i + 1);
            CHECK(std::equal(failed.trace.begin(), failed.trace.end(), expected.begin()));
            CHECK(failed.bad_reg == -1);

            if (step.action != Read || (i && expected[i - 1].action != Write)) continue;
            Fake mismatch(rails);
            mismatch.corrupt_at = i + 1;
            CHECK(!start_peripherals(mismatch));
            CHECK(mismatch.trace.size() == i + 1);
            CHECK(mismatch.bad_reg == step.reg);
            CHECK(mismatch.want == step.value && mismatch.got == (step.value ^ 1));
        }
    }
}
