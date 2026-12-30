#pragma once

namespace remote14 { class View; }
namespace remote14::demo {
bool busy();
bool complete();
bool active();
bool connected();
void draw(View &view);
void tap(int x0, int y0, int x, int y);
}
