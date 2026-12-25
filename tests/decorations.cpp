#include <gui/Gui.h>
#include "../src/decorations/Linux.h"
#include <SDL3/SDL_main.h>
#include <stdexcept>
#include <string_view>

int main(int argc, char** argv) {
    gui::Application app;
    gui::Window window("Decoration test", 640, 480);
    auto* handle = window.nativeHandle();
    const std::string_view mode = argc > 1 ? argv[1] : "gtk";
    std::unique_ptr<gui::TitleBar> bar;
#ifdef GUI_PLASMA
    if (mode == "plasma" || mode == "empty")
        bar = gui::plasmaBar();
#endif
    if (mode == "gtk" || mode == "fallback")
        bar = gui::gtkBar();
    if (!bar)
        throw std::runtime_error("Native decoration backend unavailable");
    window.enable(gui::WindowFlags::ClientSideDecorations);
    int frames = 0;
    app.run(window, [&](gui::Context& ctx) {
        if (++frames > 10)
            throw std::runtime_error("Close did not reach the window");
        if (frames != 2 && frames != 4)
            return;
        const float scale = SDL_GetWindowDisplayScale(handle);
        const float unit = scale / SDL_GetWindowPixelDensity(handle);
        const int width = int(ctx.automatic().size.x + 0.5f);
        bar->update(handle, width, scale, 0, 0);
        if (bar->height <= 0 || bar->image.commands().size() <= bar->height ||
            ctx.manual().origin.y <= 0)
            throw std::runtime_error("Missing native title bar");
        if (mode == "empty") {
            if (!bar->buttons.empty())
                throw std::runtime_error("Expected empty decoration");
            SDL_Event close{};
            close.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
            close.window.windowID = SDL_GetWindowID(handle);
            SDL_PushEvent(&close);
            return;
        }
        for (auto [action, r] : bar->buttons) {
            if (action != 'X')
                continue;
            if ((mode == "plasma" || mode == "fallback") && r.x > width / 2)
                throw std::runtime_error("Expected left close");
            for (auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                SDL_Event e{};
                e.button.type = type;
                e.button.windowID = SDL_GetWindowID(handle);
                e.button.button = SDL_BUTTON_LEFT;
                e.button.x = (r.x + r.width / 2) * unit;
                e.button.y = (r.y + r.height / 2) * unit;
                if (frames == 2 && type == SDL_EVENT_MOUSE_BUTTON_UP)
                    e.button.y += 100 * unit;
                if (!SDL_PushEvent(&e))
                    throw std::runtime_error(SDL_GetError());
            }
            return;
        }
        throw std::runtime_error("Missing close button");
    });
    window.enable(gui::WindowFlags::ServerSideDecorations);
    return frames >= (mode == "empty" ? 2 : 4) &&
                   !(SDL_GetWindowFlags(handle) & SDL_WINDOW_BORDERLESS)
               ? 0
               : 1;
}
