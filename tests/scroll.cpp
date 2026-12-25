#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cairo.h>
#include <cmath>
#include <stdexcept>

using namespace gui;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

int main(int, char**) {
    App app;
    auto w = app.createWindow("Scroll", {.width = 360, .height = 300});
    Scroll state;
    int clicks = 0, rows = 12;
    std::string clicked;
    w.update += [&] {
        Column({.width = Fill(), .height = Fill()}, [&] {
            Text("Header", {.width = Fill(), .height = Fixed(26)});
            ScrollView(state, {.width = Fill(), .height = Fixed(200), .padding = 10, .gap = 8,
                               .id = "view"},
                       [&] {
                           for (int i = 0; i < rows; ++i) {
                               std::string id = "row" + std::to_string(i);
                               if (Button(std::format("Row {}", i),
                                          {.width = Fill(), .height = Fixed(40),
                                           .css = i == 0 ? "background:#ff0000"
                                                 : i == 4 ? "background:#00ff00" : "",
                                           .id = id})) {
                                   ++clicks;
                                   clicked = id;
                               }
                           }
                       });
            Row({.width = Fill(), .height = Fixed(40), .css = "background:#0000ff"}, [] {});
        });
    };
    auto* handle = w.nativeHandle();
    const float unit = SDL_GetWindowDisplayScale(handle) / SDL_GetWindowPixelDensity(handle);
    auto wheel = [&](float x, float y, float dy) {
        SDL_Event e{};
        e.wheel.type = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.windowID = SDL_GetWindowID(handle);
        e.wheel.y = dy;
        e.wheel.mouse_x = x * unit;
        e.wheel.mouse_y = y * unit;
        SDL_PushEvent(&e);
    };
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
    auto pixel = [&](const char* file, int x, int y) {
        auto* png = cairo_image_surface_create_from_png(file);
        require(cairo_surface_status(png) == CAIRO_STATUS_SUCCESS, "Could not read frame");
        auto* row = cairo_image_surface_get_data(png) + y * cairo_image_surface_get_stride(png);
        Uint32 value = reinterpret_cast<Uint32*>(row)[x];
        cairo_surface_destroy(png);
        return value;
    };
    int stage = 0, frames = 0;
    Uint64 since = SDL_GetTicks();
    float away = 0;
    w.afterDraw += [&] {
        w.requestRedraw(); // keep frames coming while the test settles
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
            require(state.offset == 0 && state.content == 588 && state.viewport == 200,
                    "Initial scroll metrics are wrong");
            w.saveFrame("scroll-top.png");
            require(pixel("scroll-top.png", 100, 56) == 0xffff0000, "First row is not at the top");
            require(pixel("scroll-top.png", 100, 240) == 0xff0000ff, "Footer is not visible");
            // Row 4 starts just below the viewport; its green must not leak into the footer.
            require(pixel("scroll-top.png", 100, 230) == 0xff0000ff,
                    "Content painted outside the scroll viewport");
            require(w.bounds("row0").has_value() && w.bounds("row4").has_value(),
                    "Row targets are missing");
            wheel(180, 130, -2); // two notches down: 96 units
            next();
            break;
        case 1:
            if (state.offset < 90)
                return;
            if (!settle())
                return;
            require(state.offset == 96 && !state.atEnd, "Wheel did not scroll the view");
            w.saveFrame("scroll-mid.png");
            // (100, 20) lies inside row 1's unclipped bounds but above the viewport clip.
            clickAt(100, 20);
            next();
            break;
        case 2:
            if (!settle())
                return;
            require(clicks == 0, "A click outside the clip reached a scrolled row");
            {
                auto r = w.bounds("row2").value();
                require(r.y > 26 && r.y + r.height < 226, "Scrolled row is not in the viewport");
                clickAt(r.x + 20, r.y + 20);
            }
            next();
            break;
        case 3:
            if (!settle())
                return;
            require(clicks == 1 && clicked == "row2", "Scrolled row did not receive its click");
            wheel(180, 130, -20); // far past the end: clamps to the bottom
            next();
            break;
        case 4:
            if (state.offset < 380)
                return;
            if (!settle())
                return;
            require(state.offset == 388 && state.atEnd, "Scroll did not clamp at the end");
            {
                auto r = w.bounds("row11").value();
                clickAt(r.x + 20, r.y + 20);
            }
            next();
            break;
        case 5:
            if (!settle())
                return;
            require(clicks == 2 && clicked == "row11", "Last row did not receive its click");
            // Sticking: a view at the end follows new content.
            state.stick = true;
            rows = 14;
            next();
            break;
        case 6:
            if (!settle())
                return;
            require(state.offset == state.content - state.viewport && state.offset > 388 &&
                        state.atEnd,
                    "Stuck view did not follow new rows");
            // Scrolling away from the end stops following.
            wheel(180, 130, 2);
            next();
            break;
        case 7:
            if (!settle())
                return;
            away = state.offset;
            require(!state.atEnd && away < state.content - state.viewport,
                    "Wheel up did not leave the end");
            rows = 16;
            next();
            // Checked after the list has grown below.
            stage = 8;
            frames = 0;
            since = SDL_GetTicks();
            break;
        case 8:
            if (!settle())
                return;
            require(std::abs(state.offset - away) < 0.01f, "Unstuck view jumped after new rows");
            require(state.content > 0 && state.offset < state.content - state.viewport,
                    "Unstuck view should not be at the end");
            w.close();
            return;
        }
    };
    return app.run();
}
