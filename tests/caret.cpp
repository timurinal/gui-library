#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cairo.h>
#include <stdexcept>

using namespace gui;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

int main(int, char**) {
    App app;
    auto w = app.createWindow("Caret", {.width = 360, .height = 180});
    std::string field;
    w.update += [&] {
        Column({.width = Fill(), .height = Fill(), .padding = 20}, [&] {
            SearchBox("", field, {.width = Fixed(260), .height = Fixed(40), .id = "field"});
        });
    };
    auto pixel = [&](const char* file, int x, int y) {
        auto* png = cairo_image_surface_create_from_png(file);
        require(cairo_surface_status(png) == CAIRO_STATUS_SUCCESS, "Could not read frame");
        auto* row = cairo_image_surface_get_data(png) + y * cairo_image_surface_get_stride(png);
        Uint32 value = reinterpret_cast<Uint32*>(row)[x];
        cairo_surface_destroy(png);
        return value;
    };
    int stage = 0;
    Uint64 last = 0, since = SDL_GetTicks();
    w.afterDraw += [&] {
        Uint64 now = SDL_GetTicks();
        if (now - since > 6000)
            throw std::runtime_error("Stalled at stage " + std::to_string(stage));
        auto fieldRect = [&] { return w.bounds("field").value(); };
        // The caret is drawn 12 units from the left edge, vertically centred.
        auto sample = [&](const char* file) {
            auto r = fieldRect();
            w.saveFrame(file);
            int x = int(r.x + 12);
            int y = int(r.y + r.height / 2);
            return pixel(file, x, y);
        };
        auto dark = [](Uint32 v) {
            return int(v >> 16 & 255) + int(v >> 8 & 255) + int(v & 255) < 450;
        };
        switch (stage) {
        case 0:
            w.focus("field");
            stage = 1;
            since = now;
            return;
        case 1: {
            Uint32 on = sample("caret-on.png");
            require(dark(on), "Focused field did not show the caret");
            last = now;
            stage = 2;
            break;
        }
        case 2: {
            // Wait for the blink timer frame; unrelated window events may repaint earlier.
            Uint64 elapsed = now - last;
            if (elapsed < 380) {
                if (elapsed > 3000)
                    throw std::runtime_error("Caret off blink stalled");
                return;
            }
            require(elapsed < 2500, "Caret blink wake was too late");
            Uint32 off = sample("caret-off.png");
            require(!dark(off), "Caret did not blink off");
            last = now;
            stage = 3;
            break;
        }
        case 3: {
            Uint64 elapsed = now - last;
            if (elapsed < 380) {
                if (elapsed > 3000)
                    throw std::runtime_error("Caret on blink stalled");
                return;
            }
            require(elapsed < 2500, "Caret on-toggle timing is wrong");
            Uint32 on = sample("caret-on-again.png");
            require(dark(on), "Caret did not blink back on");
            w.close();
            return;
        }
        }
    };
    return app.run();
}
