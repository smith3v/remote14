#pragma once

#include "../dash14/match.hpp"

namespace remote14::wifi { class NvsStore; }

namespace remote14::dash14 {
void match_step(MatchResult &, wifi::NvsStore &, MatchCommand, bool storage, bool connected);
}
