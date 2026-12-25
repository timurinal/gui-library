#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>

using namespace gui;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

int main(int, char**) {
    App app;
    auto w = app.createWindow("Post", {.width = 400, .height = 240});
    auto mainThread = std::this_thread::get_id();
    bool wrongThread = false;
    int enabledClicks = 0, otherClicks = 0, seen = 0;
    std::atomic<int> postedDone{0};
    std::atomic<bool> firstSeen{false};
    std::chrono::steady_clock::time_point started{};
    std::thread worker;
    w.update += [&] {
        Column({.width = Fill(), .height = Fill(), .padding = 16, .gap = 10}, [&] {
            Text(std::format("seen {}", seen), {.width = Fill()});
            Row({.gap = 8}, [&] {
                if (Button("Off", {.width = Fixed(100), .height = Fixed(38), .id = "off", .disabled = true}))
                    throw std::runtime_error("Disabled button fired");
                if (Button("On", {.width = Fixed(100), .height = Fixed(38), .id = "on"}))
                    ++enabledClicks;
                if (Button("Next", {.width = Fixed(100), .height = Fixed(38), .id = "next"}))
                    ++otherClicks;
            });
        });
    };
    auto* handle = w.nativeHandle();
    const float unit = SDL_GetWindowDisplayScale(handle) / SDL_GetWindowPixelDensity(handle);
    auto clickAt = [&](float x, float y) {
        for (auto t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
            SDL_Event e{};
            e.button.type = t;
            e.button.windowID = SDL_GetWindowID(handle);
            e.button.button = SDL_BUTTON_LEFT;
            e.button.x = x * unit;
            e.button.y = y * unit;
            SDL_PushEvent(&e);
        }
    };
    auto key = [&](SDL_Keycode code) {
        SDL_Event e{};
        e.key.type = SDL_EVENT_KEY_DOWN;
        e.key.windowID = SDL_GetWindowID(handle);
        e.key.key = code;
        SDL_PushEvent(&e);
    };
    int stage = 0, frames = 0;
    Uint64 since = SDL_GetTicks();
    w.afterDraw += [&] {
        w.requestRedraw();
        if (SDL_GetTicks() - since > 5000)
            throw std::runtime_error("Stalled at stage " + std::to_string(stage));
        auto next = [&] {
            ++stage;
            frames = 0;
            since = SDL_GetTicks();
        };
        auto settle = [&] { return ++frames >= 3; };
        switch (stage) {
        case 0:
            if (!settle())
                return;
            require(!w.bounds("off").has_value(), "Disabled button is in the target list");
            {
                auto on = w.bounds("on").value();
                // The disabled button sits just left of "On" with the same width and gap.
                clickAt(on.x - 8 - on.width / 2, on.y + on.height / 2);
            }
            next();
            break;
        case 1:
            if (!settle())
                return;
            require(enabledClicks == 0 && otherClicks == 0, "Disabled button or a neighbour fired");
            key(SDLK_TAB); // first focusable is "On"
            key(SDLK_RETURN);
            next();
            break;
        case 2:
            if (enabledClicks < 1)
                return;
            if (!settle())
                return;
            require(otherClicks == 0, "Return activated the wrong button");
            key(SDLK_TAB);
            key(SDLK_RETURN);
            next();
            break;
        case 3:
            if (!settle())
                return;
            require(enabledClicks == 1 && otherClicks == 1,
                    "Tab order did not skip the disabled button");
            // A worker thread streams updates through post().
            started = std::chrono::steady_clock::now();
            worker = std::thread([&] {
                for (int i = 0; i < 20; ++i) {
                    w.post([&] {
                        if (std::this_thread::get_id() != mainThread)
                            wrongThread = true;
                        ++seen;
                    });
                    postedDone = i + 1;
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
            });
            next();
            break;
        case 4:
            if (!firstSeen && seen > 0) {
                firstSeen = true;
                auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - started)
                              .count();
                require(ms < 250, "Posted work waited for the idle timeout");
            }
            if (seen < 20)
                return;
            require(!wrongThread, "Posted callback ran off the UI thread");
            require(seen == 20, "Lost a posted update");
            require(postedDone == 20, "Worker did not finish");
            worker.join();
            w.close();
            return;
        }
    };
    int result = app.run();
    if (worker.joinable())
        worker.join();
    return result;
}
