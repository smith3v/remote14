#pragma once

#include "view.hpp"

namespace remote14::selftest {
void begin();
void run(View &view);
[[noreturn]] void stop(const char *reason);
unsigned finish_display();
bool allocations_ok();
}
