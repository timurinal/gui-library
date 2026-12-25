#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cmath>
#include <stdexcept>
#include <utility>

using namespace gui;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

int main(int, char**) {
    App app;
    auto w = app.createWindow("List", {.width = 400, .height = 360});
    Scroll state{.stick = true};
    int count = 2000, built = 0, lastFrameBuilt = 0, firstFrameBuilt = 0, clicks = 0;
    std::string clicked;
    w.update += [&] {
        Column({.width = Fill(), .height = Fill()}, [&] {
            ListView(state, count,
                     [&](int i) {
                         ++built;
                         std::string id = "item" + std::to_string(i);
                         if (Button(std::format("Item {}", i),
                                    {.width = Fill(), .height = Fixed(40), .id = id})) {
                             ++clicks;
                             clicked = id;
                         }
                     },
                     {.width = Fill(), .height = Fill(), .padding = 10, .gap = 4, .id = "list"});
        });
    };
    auto* handle = w.nativeHandle();
    auto wheel = [&](float x, float y, float dy) {
        SDL_Event e{};
        e.wheel.type = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.windowID = SDL_GetWindowID(handle);
        e.wheel.y = dy;
        e.wheel.mouse_x = x;
        e.wheel.mouse_y = y;
        SDL_PushEvent(&e);
    };
    auto clickAt = [&](float x, float y) {
        for (auto t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
            SDL_Event e{};
            e.button.type = t;
            e.button.windowID = SDL_GetWindowID(handle);
            e.button.button = SDL_BUTTON_LEFT;
            e.button.x = x;
            e.button.y = y;
            SDL_PushEvent(&e);
        }
    };
    int stage = 0, frames = 0;
    Uint64 since = SDL_GetTicks();
    float away = 0;
    w.afterDraw += [&] {
        w.requestRedraw(); // keep frames coming while the test settles
        int frameBuilt = std::exchange(built, 0);
        if (SDL_GetTicks() - since > 5000)
            throw std::runtime_error("Stalled at stage " + std::to_string(stage));
        auto next = [&] {
            ++stage;
            frames = 0;
            since = SDL_GetTicks();
        };
        auto settle = [&] { return ++frames >= 3; };
        switch (stage) {
        case 0: // the first frame measures every row once, then only nearby rows are built
            if (frames == 0) {
                firstFrameBuilt = frameBuilt;
                require(state.offset == state.content - state.viewport && state.offset > 0,
                        "Stick-to-end list did not start at the end");
                require(!w.bounds("item0").has_value() && w.bounds("item1999").has_value(),
                        "Only rows near the viewport should be built");
            }
            if (!settle())
                return;
            require(frameBuilt <= 10, "Steady frame built rows far outside the viewport");
            require(firstFrameBuilt >= 2000, "First frame should have measured every row once");
            {
                auto r = w.bounds("item1999").value();
                clickAt(r.x + 20, r.y + 20);
            }
            next();
            break;
        case 1:
            if (!settle())
                return;
            require(clicks == 1 && clicked == "item1999", "Visible last row did not click");
            wheel(200, 180, 3); // scroll up three notches
            next();
            break;
        case 2:
            if (!settle())
                return;
            away = state.offset;
            require(!state.atEnd && away < state.content - state.viewport,
                    "Wheel did not scroll the list away from the end");
            require(frameBuilt <= 10, "Scrolling should still only build nearby rows");
            count += 5; // append while scrolled away: only the new rows are measured
            next();
            break;
        case 3:
            if (!settle())
                return;
            require(std::abs(state.offset - away) < 0.01f, "List jumped while scrolled away");
            require(frameBuilt <= 20, "Appending only measured the new rows");
            require(!w.bounds("item5").has_value(), "Far row was built");
            wheel(200, 180, -50); // back to the bottom
            next();
            break;
        case 4:
            if (!settle())
                return;
            require(state.offset == state.content - state.viewport && state.content > 0,
                    "List did not reach the end");
            require(w.bounds("item2004").has_value(), "Appended row is not visible at the end");
            count += 5; // appending at the end keeps following
            next();
            break;
        case 5:
            if (!settle())
                return;
            require(w.bounds("item2009").has_value() && state.atEnd &&
                        state.offset == state.content - state.viewport,
                    "Stuck list did not follow appended rows");
            w.close();
            return;
        }
    };
    return app.run();
}
