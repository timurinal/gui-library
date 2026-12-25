#include <gui/gui.hpp>

#include <stdexcept>

void exerciseCounter(gui::App& app, gui::AppWindow window, int& count, int argc, char** argv) {
    window.afterDraw += [&app, window, &count, argc, argv, step = 0, theme = 0]() mutable {
        const int expected[] = {0, 1, 2, 1, 0};
        const char* buttons[] = {"+", "+", "−", "Reset"};
        if (step && count == expected[step - 1])
            return;
        if (count != expected[step])
            throw std::runtime_error("Unexpected count");
        if (step == 4) {
            if(theme && argc>1)
                window.saveFrame(std::string(argv[1])+"-"+std::to_string(theme)+".png");
            if(theme<4) app.setTheme(gui::Theme(++theme));
            else window.close();
            return;
        }
        if (!step && argc > 1)
            window.saveFrame(argv[1]);
        auto r = window.bounds(buttons[step++]).value();
        auto* handle = window.nativeHandle();
        float unit = SDL_GetWindowDisplayScale(handle) / SDL_GetWindowPixelDensity(handle);
        for (auto t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
            SDL_Event e{};
            e.button.type = t;
            e.button.windowID = SDL_GetWindowID(handle);
            e.button.button = SDL_BUTTON_LEFT;
            e.button.x = (r.x + r.width / 2) * unit;
            e.button.y = (r.y + r.height / 2) * unit;
            SDL_PushEvent(&e);
        }
    };
}
