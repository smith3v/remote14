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
    uint32_t fingerprint = 0;

    void show()
    {
        check(SDL_RenderCopy(renderer, texture, nullptr, nullptr) == 0);
        if (test) {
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

void loop(int fd, Display &display, bool test)
{
    Controls controls;
    Benchmark bench;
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
            bench.next(controls, display, score)) return;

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
    if (argc != 2) return 1;
    std::signal(SIGPIPE, SIG_IGN);
    const auto *flag = std::getenv("BENCH");
    const bool test = flag && !std::strcmp(flag, "1");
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
