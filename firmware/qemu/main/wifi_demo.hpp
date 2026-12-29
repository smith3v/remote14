#pragma once
#include <cstdint>

namespace remote14 { class View; }
namespace remote14::demo {
bool expire_setup(std::uint32_t now);
bool busy();
bool complete();
bool active();
bool connected();
void draw(View &view);
void tap(int x0, int y0, int x, int y);
}
