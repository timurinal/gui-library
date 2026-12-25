#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdexcept>

using namespace gui;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

int main(int, char**) {
    App app;
    app.setStyleSheet("Clickable { background:#eeeeee; border-radius:6 }");
    auto w = app.createWindow("Cursor", {.width = 460, .height = 420});
    std::string field, editor;
    w.update += [&] {
        Column({.width = Fill(), .height = Fill(), .padding = 16, .gap = 12}, [&] {
            Button("Btn", {.width = Fixed(120), .height = Fixed(38), .id = "btn"});
            SearchBox("Type here", field, {.width = Fixed(180), .height = Fixed(38), .id = "field"});
            TextEditor(editor, {.id = "editor", .lineNumbers = false});
            Clickable("card", {.width = Fixed(140), .height = Fixed(44), .className = "card"},
                      [] {});
            Button("Split", {.width = Fixed(60), .height = Fixed(30), .id = "split",
                             .cursor = Cursor::ResizeHorizontal});
            Button("Off", {.width = Fixed(80), .height = Fixed(30), .id = "off",
                           .disabled = true});
        });
    };
    auto* handle = w.nativeHandle();
    const float unit = SDL_GetWindowDisplayScale(handle) / SDL_GetWindowPixelDensity(handle);
    auto moveTo = [&](float x, float y) {
        SDL_Event e{};
        e.motion.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.windowID = SDL_GetWindowID(handle);
        e.motion.x = x * unit;
        e.motion.y = y * unit;
        SDL_PushEvent(&e);
    };
    auto moveToId = [&](const std::string& id) {
        auto r = w.bounds(id).value();
        moveTo(r.x + r.width / 2, r.y + r.height / 2);
    };
    SDL_Cursor *defaultCur = nullptr, *buttonCur = nullptr, *textCur = nullptr;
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
            moveTo(456, 4); // top-right padding: no widget
            next();
            break;
        case 1:
            if (!settle())
                return;
            defaultCur = SDL_GetCursor();
            require(defaultCur != nullptr, "Default cursor was not set");
            moveToId("btn");
            next();
            break;
        case 2:
            if (!settle())
                return;
            buttonCur = SDL_GetCursor();
            require(buttonCur && buttonCur != defaultCur, "Button did not show a pointer cursor");
            moveToId("field");
            next();
            break;
        case 3:
            if (!settle())
                return;
            textCur = SDL_GetCursor();
            require(textCur && textCur != buttonCur && textCur != defaultCur,
                    "SearchBox did not show the text cursor");
            moveToId("editor");
            next();
            break;
        case 4:
            if (!settle())
                return;
            require(SDL_GetCursor() == textCur, "TextEditor did not share the text cursor");
            moveToId("card");
            next();
            break;
        case 5:
            if (!settle())
                return;
            require(SDL_GetCursor() == buttonCur, "Clickable did not show the pointer cursor");
            moveToId("split");
            next();
            break;
        case 6: {
            if (!settle())
                return;
            auto splitCur = SDL_GetCursor();
            require(splitCur && splitCur != buttonCur && splitCur != textCur &&
                        splitCur != defaultCur,
                    "Resize cursor override was not applied");
            auto r = w.bounds("split").value();
            moveTo(r.x + 40, r.y + r.height + 12 + 15); // over the disabled button
            next();
            break;
        }
        case 7:
            if (!settle())
                return;
            require(SDL_GetCursor() == defaultCur, "Disabled button should show the default cursor");
            moveToId("btn");
            next();
            break;
        case 8:
            if (!settle())
                return;
            require(SDL_GetCursor() == buttonCur, "Cursor did not update on the way back");
            {
                SDL_Event e{};
                e.window.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
                e.window.windowID = SDL_GetWindowID(handle);
                SDL_PushEvent(&e);
            }
            next();
            break;
        case 9:
            if (!settle())
                return;
            require(SDL_GetCursor() == defaultCur, "Leaving the window did not reset the cursor");
            w.close();
            return;
        }
    };
    return app.run();
}
