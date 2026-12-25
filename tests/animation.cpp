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
    app.setStyleSheet(R"(
        @keyframes pulse {
            from { background:#ff0000; }
            50% { background:#0000ff; }
            to { background:#ff0000; }
        }
        .t { background:#ff0000; box-shadow:0 2 4 #00000000;
             transition: background 240ms linear, box-shadow 240ms linear; }
        .t:hover { background:#0000ff; box-shadow:0 14 18 #00000080; }
        .p { background:#ff0000; animation: pulse 600ms linear infinite; }
    )");
    auto w = app.createWindow("Animation", {.width = 360, .height = 260});
    bool showPulse = false;
    int clicks = 0;
    w.update += [&] {
        Column({.width = Fill(), .height = Fill(), .padding = 20, .gap = 16}, [&] {
            if (Clickable("t", {.width = Fixed(160), .height = Fixed(70), .className = "t"},
                          [&] { Text("Hover", {.width = Fill()}); }))
                ++clicks;
            if (showPulse)
                Clickable("p", {.width = Fixed(160), .height = Fixed(60), .className = "p"},
                          [&] { Text("Pulse", {.width = Fill()}); });
        });
    };
    auto* handle = w.nativeHandle();
    const float unit = SDL_GetWindowDisplayScale(handle) / SDL_GetWindowPixelDensity(handle);
    auto pixel = [&](const char* file, int x, int y) {
        auto* png = cairo_image_surface_create_from_png(file);
        require(cairo_surface_status(png) == CAIRO_STATUS_SUCCESS, "Could not read frame");
        auto* row = cairo_image_surface_get_data(png) + y * cairo_image_surface_get_stride(png);
        Uint32 value = reinterpret_cast<Uint32*>(row)[x];
        cairo_surface_destroy(png);
        return value;
    };
    Uint64 hoverStart = 0, pulseStart = 0, idleStart = 0;
    bool midSaved = false, endSaved = false, pulseA = false;
    Uint32 shadowStart = 0, pulseColor = 0;
    int stage = 0;
    Uint64 lastFrame = SDL_GetTicks();
    w.afterDraw += [&] {
        Uint64 now = SDL_GetTicks();
        Uint64 gap = now - lastFrame;
        lastFrame = now;
        if (now - hoverStart > 6000 && stage < 2)
            throw std::runtime_error("Stalled waiting for transition frames");
        switch (stage) {
        case 0: {
            auto r = w.bounds("t").value();
            w.saveFrame("anim-start.png");
            shadowStart = pixel("anim-start.png", int(r.x + r.width / 2),
                                int(r.y + r.height + 8));
            SDL_Event m{};
            m.motion.type = SDL_EVENT_MOUSE_MOTION;
            m.motion.windowID = SDL_GetWindowID(handle);
            m.motion.x = (r.x + r.width / 2) * unit;
            m.motion.y = (r.y + r.height / 2) * unit;
            SDL_PushEvent(&m);
            hoverStart = now;
            stage = 1;
            break;
        }
        case 1: {
            Uint64 elapsed = now - hoverStart;
            auto r = w.bounds("t").value();
            if (!midSaved && elapsed >= 90) {
                w.saveFrame("anim-mid.png");
                Uint32 mid = pixel("anim-mid.png", int(r.x + r.width / 2),
                                   int(r.y + r.height / 2));
                require((mid >> 16 & 255) > 30 && (mid & 255) > 30,
                        "Transition did not interpolate the background");
                midSaved = true;
            }
            if (!endSaved && elapsed >= 330) {
                w.saveFrame("anim-end.png");
                Uint32 end =
                    pixel("anim-end.png", int(r.x + r.width / 2), int(r.y + r.height / 2));
                Uint32 shadow =
                    pixel("anim-end.png", int(r.x + r.width / 2), int(r.y + r.height + 8));
                require(end == 0xff0000ff, "Transition did not reach the hover colour");
                require(shadow != shadowStart && (shadow & 255) < 240,
                        "Shadow transition did not animate");
                idleStart = now;
                endSaved = true;
            }
            if (endSaved && gap >= 300) {
                // Nothing is animating now, so the loop went idle instead of redrawing.
                showPulse = true;
                w.requestRedraw();
                pulseStart = now;
                stage = 2;
            }
            break;
        }
        case 2: {
            auto r = w.bounds("p").value();
            Uint64 elapsed = now - pulseStart;
            if (!pulseA && elapsed >= 120) {
                w.saveFrame("anim-pulse-a.png");
                pulseColor = pixel("anim-pulse-a.png", int(r.x + r.width / 2),
                                   int(r.y + r.height / 2));
                pulseA = true;
                require((pulseColor & 255) > 30 || (pulseColor >> 16 & 255) > 30,
                        "Pulse colour is invalid");
            }
            if (pulseA && elapsed >= 420) {
                w.saveFrame("anim-pulse-b.png");
                Uint32 later =
                    pixel("anim-pulse-b.png", int(r.x + r.width / 2), int(r.y + r.height / 2));
                require(later != pulseColor, "Keyframes did not animate over time");
                w.close();
            }
            break;
        }
        }
    };
    return app.run();
}
