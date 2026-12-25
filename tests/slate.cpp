#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#include <stdexcept>

void exercise(gui::AppWindow window) {
    window.afterDraw += [window, stage = 0]() mutable {
        auto* handle = window.nativeHandle();
        auto key = [&](SDL_Keycode code) {
            SDL_Event e{};
            e.key.type = SDL_EVENT_KEY_DOWN;
            e.key.windowID = SDL_GetWindowID(handle);
            e.key.key = code;
            e.key.mod = SDL_KMOD_CTRL;
            SDL_PushEvent(&e);
        };
        auto click = [&](std::string id, std::string dest = "", Uint8 button = SDL_BUTTON_LEFT) {
            auto r = window.bounds(id).value();
            float unit = SDL_GetWindowDisplayScale(handle) / SDL_GetWindowPixelDensity(handle);
            for (auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                SDL_Event e{};
                e.button.type = type;
                e.button.windowID = SDL_GetWindowID(handle);
                if (type == SDL_EVENT_MOUSE_BUTTON_UP && !dest.empty()) {
                    r = window.bounds(dest).value();
                    SDL_Event motion{};
                    motion.motion.type = SDL_EVENT_MOUSE_MOTION;
                    motion.motion.windowID = e.button.windowID;
                    motion.motion.x = (r.x + r.width / 2) * unit;
                    motion.motion.y = (r.y + r.height / 2) * unit;
                    SDL_PushEvent(&motion);
                }
                e.button.button = button;
                e.button.x = (r.x + r.width / 2) * unit;
                e.button.y = (r.y + r.height / 2) * unit;
                SDL_PushEvent(&e);
            }
        };
        switch (stage) {
        case 0:
            window.saveFrame("editor.png");
            key(SDLK_A);
            {
                SDL_Event e{};
                e.text.type = SDL_EVENT_TEXT_INPUT;
                e.text.windowID = SDL_GetWindowID(handle);
                e.text.text = "Edited — café";
                SDL_PushEvent(&e);
            }
            key(SDLK_Z);
            key(SDLK_Y);
            click("tab.3", "tab.1");
            stage = 6;
            break;
        case 6:
            if (window.bounds("tab.3").value().x >= window.bounds("tab.2").value().x)
                break;
            if (!window.bounds("doc3"))
                throw std::runtime_error("Drag lost active editor");
            window.saveFrame("dirty.png");
            key(SDLK_S);
            click("settings");
            stage = 1;
            break;
        case 1:
            if (!window.bounds("lines"))
                break;
            window.saveFrame("settings.png");
            click("theme");
            click("theme");
            click("lines");
            click("wrap");
            click("Done");
            ++stage;
            break;
        case 2:
            if (!window.bounds("doc3"))
                break;
            window.saveFrame("glass.png");
            click("menu.toggle");
            ++stage;
            break;
        case 3:
            if (!window.bounds("menu.View.Sidebar"))
                break;
            window.saveFrame("menu.png");
            click("menu.View.Sidebar");
            ++stage;
            break;
        case 4:
            if (window.bounds("search"))
                break;
            click("new");
            ++stage;
            break;
        case 5:
            if (!window.bounds("doc4") || !window.bounds("tab.4.close"))
                break;
            click("tab.4.close");
            stage = 7;
            break;
        case 7:
            if (window.bounds("tab.4"))
                break;
            click("tab.2", "", SDL_BUTTON_MIDDLE);
            stage = 8;
            break;
        case 8:
            if (window.bounds("tab.2"))
                break;
            key(SDLK_W);
            stage = 9;
            break;
        case 9:
            if (!window.bounds("tab.1"))
                window.close();
        }
    };
}
