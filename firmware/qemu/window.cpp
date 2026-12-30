#include "wire.hpp"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <stdexcept>
#include <sys/socket.h>

namespace {
constexpr int size = 480;
constexpr char title[] = "Remote14 · ESP32-C6 QEMU";

void check(bool ok, const char *reason = nullptr)
{
    if (!ok) throw std::runtime_error(reason ? reason : SDL_GetError());
}

struct Display {
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    std::array<uint16_t, size * 32> pixels{};
    SDL_Rect rect{};
    int filled = 0;
    bool needSize = false;
    unsigned frames = 0;
    bool test = false;
    bool wifi = false;
    int boot = 0;
    std::array<uint32_t, 4> labels{};
    std::array<bool, 4> joined{};
    uint32_t fingerprint = 0, qr = 0;
    unsigned black = 0;

    void show()
    {
        check(SDL_RenderCopy(renderer, texture, nullptr, nullptr) == 0);
        if (wifi) {
            std::array<uint16_t, size * size> screen{};
            check(SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_RGB565,
                                       screen.data(), size * 2) == 0);
            fingerprint = 0;
            for (auto pixel : screen) fingerprint = 31 * fingerprint + pixel;
            qr = 0;
            black = 0;
            for (int y = 86; y < 284; ++y)
                for (int x = 141; x < 339; ++x) {
                    const auto pixel = screen[y * size + x];
                    qr = 31 * qr + pixel;
                    if (pixel == 0) ++black;
                }
            // Only a connected row renders the SSID in mint.
            for (unsigned i = 0; i < joined.size(); ++i) {
                unsigned green = 0;
                for (int y = 98 + 75 * i; y < 130 + 75 * i; ++y)
                    for (int x = 36; x < 200; ++x) {
                        auto pixel = screen[y * size + x];
                        if ((pixel >> 11) < 17 && ((pixel >> 5) & 63) > 48) ++green;
                    }
                joined[i] = green > 20;
                labels[i] = 0;
                for (int y = 110 + 75 * i; y < 141 + 75 * i; ++y)
                    for (int x = 330; x < 446; ++x)
                        labels[i] = 31 * labels[i] + screen[y * size + x];
            }
        } else if (test) {
            // Read back a horizontal band through both totals to catch blank or stale textures.
            SDL_Rect band{0, 164, size, 16};
            std::array<uint16_t, size * 16> sample{};
            check(SDL_RenderReadPixels(renderer, &band, SDL_PIXELFORMAT_RGB565,
                                       sample.data(), size * 2) == 0);
            fingerprint = 0;
            for (auto pixel : sample) fingerprint = 31 * fingerprint + pixel;
        }
        SDL_RenderPresent(renderer);
    }

    bool receive(wire::Pair p)
    {
        if (needSize) {
            check(p.a && p.b && rect.x + p.a <= size && rect.y + p.b <= size &&
                  unsigned(p.a) * p.b <= pixels.size(), "Invalid strip size");
            rect.w = p.a;
            rect.h = p.b;
            needSize = false;
        } else if (rect.w) {
            int length = rect.w * rect.h;
            check(p.a && p.a <= length - filled, "Invalid pixel run");
            std::fill_n(pixels.begin() + filled, p.a, p.b);
            filled += p.a;
            if (filled == length) {
                check(SDL_UpdateTexture(texture, &rect, pixels.data(), rect.w * 2) == 0);
                filled = rect.w = 0;
            }
        } else if (p.a == wire::present) {
            show();
            ++frames;
        } else if (p.a == wire::ack) {
            return true;
        } else {
            check(p.a < size && p.b < size, "Invalid strip origin");
            rect.x = p.a;
            rect.y = p.b;
            needSize = true;
        }
        return false;
    }
};

struct Controls {
    std::deque<wire::Input> pending;
    bool pressed = false;
    unsigned outstanding = 0;

    void queue(wire::Kind kind, int x = 0, int y = 0)
    {
        check(pending.size() < 128, "Input queue full");
        pending.push_back({kind, uint16_t(x), uint16_t(y)});
    }

    void cancel()
    {
        if (pressed) queue(wire::Cancel);
        pressed = false;
    }

    void pointer(wire::Kind kind, int x, int y)
    {
        if (x < 0 || y < 0 || x >= size || y >= size) return cancel();
        if (kind == wire::Press) pressed = true;
        if (pressed) queue(kind, x, y);
        if (kind == wire::Release) pressed = false;
    }

    void event(const SDL_Event &e)
    {
        switch (e.type) {
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT)
                pointer(e.type == SDL_MOUSEBUTTONDOWN ? wire::Press : wire::Release,
                        e.button.x, e.button.y);
            break;
        case SDL_MOUSEMOTION:
            pointer(wire::Move, e.motion.x, e.motion.y);
            break;
        case SDL_KEYDOWN:
            if (e.key.repeat) break;
            if (e.key.keysym.sym == SDLK_RETURN) queue(wire::Key);
            if (e.key.keysym.sym == SDLK_l) queue(wire::Power);
            break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_LEAVE ||
                e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) cancel();
            break;
        }
    }
};

// Feed the same pointer queue used by SDL and validate the guest acknowledgments.
struct Benchmark {
    unsigned step = 0, frames = 0;
    uint32_t previous = 0;
    Uint32 started = 0;
    std::array<Uint32, 20> samples{};

    bool next(Controls &controls, const Display &display, unsigned score)
    {
        if (step > 0 && step <= 21) {
            unsigned taps = step - 1;
            check(score == (taps + 1) / 2 * 100 + taps / 2, "Unexpected score");
            check(display.frames > frames, "No redraw after tap");
            check(display.fingerprint != previous, "Unchanged score pixels");
            if (taps) samples[taps - 1] = SDL_GetTicks() - started;
        }
        if (step >= 22) check(score == 1010, "Drag-return changed the score");
        if (step == 23 || step == 25) check(display.frames > frames, "Reset dialog did not change");
        if (step == 25) {
            std::sort(samples.begin(), samples.end());
            std::printf("20 taps, queue to SDL present and ACK (ms): median %.1f, p95 %u, max %u\n",
                        (samples[9] + samples[10]) / 2.0, samples[18], samples[19]);
            return true;
        }

        started = SDL_GetTicks();
        frames = display.frames;
        previous = display.fingerprint;
        int x = step == 0 || step % 2 ? 100 : 350;
        int y = 180;
        if (step == 22) { x = 400; y = 420; } // Reset dialog
        if (step == 23) { x = 350; y = 320; } // Confirm
        if (step == 24) { x = 100; y = 320; } // Cancel
        controls.pointer(wire::Press, x, y);
        if (step == 21 || step == 23) {
            controls.pointer(wire::Move, 200, y);
            controls.pointer(wire::Move, x, y);
        }
        controls.pointer(wire::Release, x, y);
        ++step;
        return false;
    }
};

// Cold boots share the same flash. Compare rendered status labels against
// Gym (Saved) and Guest (Join) on the same frame, independent of the font.
struct NvsScenario {
    uint32_t confirmation = 0;
    unsigned step = 0;

    bool next(Controls &controls, const Display &d)
    {
        constexpr SDL_Point save[] = {{100,400}, {100,195}, {200,340}, {184,430}, {320,430},
                                      {100,345}, {350,250}};
        constexpr SDL_Point once[] = {{100,400}, {100,195}, {110,250}, {100,195}, {320,430}};
        constexpr SDL_Point forget[] = {{100,400}, {100,345}, {320,430},
                                        {100,345}, {200,340}, {320,430}};
        constexpr SDL_Point verify[] = {{100,400}};
        struct Script { const SDL_Point *points; size_t length; };
        const Script scripts[] = {{save, std::size(save)}, {once, std::size(once)},
                                  {forget, std::size(forget)}, {verify, std::size(verify)}};
        auto script = scripts[d.boot - 1];
        const auto &label = d.labels;
        if (step == 1) {
            check(label[0] != label[2], "Missing Saved and Join labels");
            check(label[1] == label[d.boot == 1 ? 0 : 2], "Unexpected Phone persistence");
            bool saved = d.boot == 2 || d.boot == 3;
            check(label[3] == label[saved ? 0 : 2], "Unexpected Borrowed persistence");
        }
        if (step == 3 && d.boot == 2) check(d.joined[1], "Use once failed");
        if (step == 3 && d.boot == 3) check(d.joined[3], "Saved credential failed");
        if (step == script.length) {
            if (d.boot == 1) check(d.joined[3], "Save and join failed");
            if (d.boot == 2)
                check(!d.joined[1] && label[1] != label[0] && label[1] != label[2],
                      "Missing temporary profile");
            if (d.boot == 3) check(label[3] == label[2], "Forget failed");
            return true;
        }
        if (d.boot == 1 && step == 4)
            check(d.fingerprint == confirmation, "Leaving Forget must cancel the tap");
        auto point = script.points[step++];
        controls.pointer(wire::Press, point.x, point.y);
        if (d.boot == 1 && step == 4) {
            confirmation = d.fingerprint;
            controls.pointer(wire::Move, 176, point.y);
            controls.pointer(wire::Move, point.x, point.y);
        }
        controls.pointer(wire::Release, point.x, point.y);
        return false;
    }
};

struct WifiScenario {
    unsigned step = 0;
    uint32_t previous = 0, saved = 0;

    bool next(Controls &controls, const Display &display, unsigned score)
    {
        constexpr SDL_Point taps[] = {
            {100,400}, {320,430}, // Settings, Gym portal -> Phone
            {100,195}, {110,250}, {350,250}, {200,340}, {90,430}, {90,430},
            {100,270}, {100,250}, {90,430}, {100,250}, {320,430}, // Guest: cancel then approve
            {100,270}, {200,340}, {320,430}, // Forget Guest
            {100,345}, {350,250}, {100,345}, {320,430}, // Save Borrowed, disconnect
            {190,430}, {200,430}, {190,430}, {200,430}, // Setup, cancel, repeat
            {90,430}, {100,180}, {100,180} // Menu, Offline, Home
        };
        check(score == (step == std::size(taps) ? 100u : 0u), "Unexpected Offline score");
        if (step) check(previous != display.fingerprint, "Wi-Fi tap did not change screen");
        previous = display.fingerprint;
        if (step == 2 || step == 8) check(display.joined[1], "Expected Phone fallback");
        if (step == 5 || step == 9) saved = previous;
        if (step == 7 || step == 11) check(saved == previous, "Cancel changed network details");
        if (step == 13) check(display.joined[2], "Guest approval failed");
        if (step == 16 || step == 20)
            check(std::none_of(display.joined.begin(), display.joined.end(), [](bool b) { return b; }),
                  "Expected disconnected list");
        if (step == 21 || step == 23)
            check(display.black > 10000 && display.black < 30000, "Missing QR modules");
        if (step == 22 || step == 24)
            check(display.black < 1000, "Cancel left QR on screen");
        if (step == 21) saved = display.qr;
        if (step == 23) check(display.qr != saved, "Setup reused the previous QR");
        if (step == 18) check(display.joined[3], "Borrowed join failed");
        if (step == std::size(taps)) {
            std::printf("Wi-Fi and Offline: %u interactive taps passed\n", step);
            return true;
        }
        auto point = taps[step++];
        controls.pointer(wire::Press, point.x, point.y);
        controls.pointer(wire::Release, point.x, point.y);
        return false;
    }
};

void loop(int fd, Display &display, bool test)
{
    Controls controls;
    const auto *setup = std::getenv("SETUP");
    if (!test && setup && !std::strcmp(setup, "1")) {
        for (auto point : {SDL_Point{100, 400}, SDL_Point{190, 430}}) {
            controls.pointer(wire::Press, point.x, point.y);
            controls.pointer(wire::Release, point.x, point.y);
        }
    }
    Benchmark bench;
    WifiScenario wifi;
    NvsScenario nvs;
    unsigned score = 0;
    uint8_t bytes[16384];
    size_t used = 0;
    auto last = SDL_GetTicks();
    for (;;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT &&
                                        e.window.event == SDL_WINDOWEVENT_CLOSE)) {
                check(!test, "Benchmark interrupted");
                return;
            }
            if (display.frames && e.type == SDL_WINDOWEVENT &&
                e.window.event == SDL_WINDOWEVENT_EXPOSED) display.show();
            if (display.frames && !test) controls.event(e);
        }

        if (test && display.frames && !controls.outstanding && controls.pending.empty() &&
            (display.boot ? nvs.next(controls, display) :
             display.wifi ? wifi.next(controls, display, score) : bench.next(controls, display, score))) return;

        // Keep every movement in order. At most 72 bytes in the 128-byte UART FIFO.
        while (display.frames && controls.outstanding < wire::maxPending && !controls.pending.empty()) {
            auto input = controls.pending.front();
            check(send(fd, &input, sizeof(input), 0) == sizeof(input), "UART send failed");
            controls.pending.pop_front();
            ++controls.outstanding;
            last = SDL_GetTicks();
        }

        auto n = recv(fd, bytes + used, sizeof(bytes) - used, MSG_DONTWAIT);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
            if ((!display.frames || controls.outstanding) && SDL_GetTicks() - last > 20000)
                throw std::runtime_error("C6 response timeout");
            SDL_Delay(1);
            continue;
        }
        check(n > 0, "QEMU disconnected");
        used += n;
        size_t pos = 0;
        while (used - pos >= sizeof(wire::Pair)) {
            wire::Pair pair;
            std::memcpy(&pair, bytes + pos, sizeof(pair));
            pos += sizeof(pair);
            if (display.receive(pair)) {
                check(controls.outstanding, "Unexpected acknowledgment");
                --controls.outstanding;
                score = pair.b;
            }
        }
        used -= pos;
        std::memmove(bytes, bytes + pos, used);
    }
}
}

int main(int argc, char **argv)
{
    if (argc != 2 && argc != 3) return 1;
    const int boot = argc == 3 ? std::atoi(argv[2]) : 0;
    if (boot < 0 || boot > 4) return 1;
    std::signal(SIGPIPE, SIG_IGN);
    const auto *flag = std::getenv("BENCH");
    const bool wifi = boot || (flag && !std::strcmp(flag, "wifi"));
    const bool test = wifi || (flag && !std::strcmp(flag, "1"));
    try {
        check(SDL_Init(SDL_INIT_VIDEO) == 0);
        auto *window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                        size, size, test ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
        check(window);
        auto *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        check(renderer);
        auto *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                                          SDL_TEXTUREACCESS_STREAMING, size, size);
        check(texture);
        Display display{renderer, texture};
        display.test = test;
        display.wifi = wifi;
        display.boot = boot;
        loop(std::atoi(argv[1]), display, test);
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
    } catch (const std::exception &error) {
        std::fprintf(stderr, "QEMU window: %s\n", error.what());
        SDL_Quit();
        return 1;
    }
}
