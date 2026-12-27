#include "view.hpp"
#include <initializer_list>
#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>

using namespace remote14;
namespace {
View view;
SDL_Renderer *renderer;
SDL_Texture *texture;
bool paused;
unsigned flushed;
alignas(16) std::uint16_t pixels[480 * 32];

void require(bool ok, const char *what)
{
    if (!ok) {
        std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
        std::exit(1);
    }
}

void flush(lv_display_t *display, const lv_area_t *area, uint8_t *data)
{
    SDL_Rect rect{area->x1, area->y1, lv_area_get_width(area), lv_area_get_height(area)};
    require(rect.w * rect.h <= 480 * 32, "Partial buffer overflow");
    require(SDL_UpdateTexture(texture, &rect, data, rect.w * 2) == 0, "Texture update");
    flushed += rect.w * rect.h;
    lv_display_flush_ready(display);
}

void render()
{
    lv_timer_handler();
    lv_refr_now(nullptr);
    require(SDL_RenderCopy(renderer, texture, nullptr, nullptr) == 0, "Render");
    SDL_RenderPresent(renderer);
}

void key(SDL_Keycode code)
{
    switch (code) {
    case SDLK_RETURN: view.button(Button::Key); break;
    case SDLK_l: view.button(Button::Power); break;
    case SDLK_1: view.power(Power::Usb); break;
    case SDLK_2: view.power(Power::Unknown); break;
    case SDLK_3: view.power(Power::Battery); break;
    case SDLK_SPACE: paused = !paused; break;
    case SDLK_PERIOD: if (paused) lv_tick_inc(100); break;
    }
}

void event(const SDL_Event &e)
{
    switch (e.type) {
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        if (e.button.button != SDL_BUTTON_LEFT) break;
        if (e.type == SDL_MOUSEBUTTONDOWN) view.press(e.button.x, e.button.y);
        else view.release(e.button.x, e.button.y);
        break;
    case SDL_MOUSEMOTION: view.move(e.motion.x, e.motion.y); break;
    case SDL_KEYDOWN: if (!e.key.repeat) key(e.key.keysym.sym); break;
    case SDL_WINDOWEVENT:
        if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
            e.window.event == SDL_WINDOWEVENT_LEAVE) view.cancel();
        break;
    }
}

void pointer(Uint32 type, int x, int y)
{
    SDL_Event e{};
    e.type = type;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    event(e);
}

void smoke()
{
    render();
    require(flushed >= 480 * 480, "Initial frame");
    flushed = 0;
    pointer(SDL_MOUSEBUTTONDOWN, 180, 180);
    pointer(SDL_MOUSEBUTTONUP, 180, 180);
    render();
    require(view.selected() && flushed && flushed < 480 * 480, "Partial pointer redraw");
    key(SDLK_RETURN);
    require(!view.selected(), "KEY");
    key(SDLK_SPACE);
    const auto now = lv_tick_get();
    key(SDLK_PERIOD);
    require(lv_tick_get() - now == 100, "Clock");
    for (auto k : {SDLK_2, SDLK_3, SDLK_1}) {
        flushed = 0;
        key(k);
        render();
        require(flushed > 0, "Power redraw");
    }
}
} // namespace

int main(int argc, char **argv)
{
    const bool test = argc == 2 && !std::strcmp(argv[1], "--test");
    require(SDL_Init(SDL_INIT_VIDEO) == 0, "SDL");
    auto *window = SDL_CreateWindow("Remote14", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                    480, 480, test ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    require(window, "Window");
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    require(renderer, "Renderer");
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, 480, 480);
    require(texture, "Texture");
    lv_init();
    auto *display = lv_display_create(480, 480);
    require(display, "LVGL display");
    lv_display_set_buffers(display, pixels, nullptr, sizeof pixels, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    view.start();
    view.power(Power::Usb);
    if (test) {
        smoke();
    } else {
        auto last = SDL_GetTicks();
        bool running = true;
        while (running) {
            const auto now = SDL_GetTicks();
            if (!paused) lv_tick_inc(now - last);
            last = now;
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT) running = false;
                event(e);
            }
            render();
            SDL_Delay(16);
        }
    }
    lv_display_delete(display);
    lv_deinit();
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
