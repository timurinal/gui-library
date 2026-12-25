#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdexcept>

using namespace gui;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

// Each stage waits for the previous stage's input to show up in application
// state, then queues the next input. Nothing may assume that the frame after
// a pushed event has already processed it.
int main(int, char**) {
    App app;
    auto w = app.createWindow("Keyboard", {.width = 520, .height = 420});
    std::string text, composer = "hello", notes = "ab";
    int sent = 0, a = 0, b = 0, editorSent = 0, toggled = 0;
    w.setMenu({{"View", {{"Toggle", 0, [&] { ++toggled; }}}}});
    w.update += [&] {
        Column({.width = Fill(), .height = Fill(), .padding = 20, .gap = 12}, [&] {
            Row({.gap = 8}, [&] {
                if (Button("A", {.id = "a"}))
                    ++a;
                if (Button("B", {.id = "b"}))
                    ++b;
                MenuButton();
            });
            if (SearchBox("Type…", text, {.width = Fill(), .id = "field"}))
                ++sent;
            Row({.height = Fixed(90), .gap = 8}, [&] {
                if (TextEditor(composer, {.id = "composer", .lineNumbers = false, .submitOnEnter = true}))
                    ++editorSent;
                TextEditor(notes, {.id = "notes", .lineNumbers = false, .tabIndent = true});
            });
        });
    };
    auto* handle = w.nativeHandle();
    const float unit = SDL_GetWindowDisplayScale(handle) / SDL_GetWindowPixelDensity(handle);
    auto key = [&](SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE, bool up = false) {
        SDL_Event e{};
        e.key.type = up ? SDL_EVENT_KEY_UP : SDL_EVENT_KEY_DOWN;
        e.key.windowID = SDL_GetWindowID(handle);
        e.key.key = code;
        e.key.mod = mod;
        SDL_PushEvent(&e);
    };
    auto type = [&](const char* s) {
        SDL_Event e{};
        e.text.type = SDL_EVENT_TEXT_INPUT;
        e.text.windowID = SDL_GetWindowID(handle);
        e.text.text = s;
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
    auto click = [&](std::string id) {
        auto r = w.bounds(id).value();
        clickAt(r.x + r.width / 2, r.y + r.height / 2);
    };
    int stage = 0;
    Uint64 since = SDL_GetTicks();
    w.afterDraw += [&] {
        if (SDL_GetTicks() - since > 5000)
            throw std::runtime_error("Stalled at stage " + std::to_string(stage));
        auto next = [&] {
            ++stage;
            since = SDL_GetTicks();
        };
        switch (stage) {
        case 0:
            click("field");
            type("hi");
            next();
            break;
        case 1: // the click focused the field and the text arrived
            if (text != "hi")
                return;
            w.saveFrame("keyboard-field.png");
            key(SDLK_RETURN);
            next();
            break;
        case 2:
            if (sent != 1)
                return;
            clickAt(4, 4); // the column's padding hits no widget
            type("x");
            key(SDLK_RETURN);
            key(SDLK_TAB); // from nothing this reaches the first button
            key(SDLK_RETURN);
            next();
            break;
        case 3:
            if (a != 1)
                return;
            require(text == "hi" && sent == 1 && editorSent == 0,
                    "Clicking outside did not release the field");
            w.saveFrame("keyboard-tab.png"); // A carries the keyboard focus ring
            key(SDLK_TAB);
            key(SDLK_SPACE);
            key(SDLK_SPACE, SDL_KMOD_NONE, true);
            next();
            break;
        case 4:
            if (b != 1)
                return;
            key(SDLK_TAB);
            key(SDLK_RETURN); // opens the menu from the keyboard
            next();
            break;
        case 5:
            if (!w.bounds("menu.View.Toggle"))
                return;
            key(SDLK_DOWN);
            key(SDLK_RETURN); // picks the first item
            next();
            break;
        case 6:
            if (toggled != 1 || w.bounds("menu.View.Toggle")) // the frame that picks closes it next
                return;
            key(SDLK_TAB); // leaves the menu button for the field
            key(SDLK_TAB); // then the composer
            key(SDLK_RETURN);
            next();
            break;
        case 7:
            if (editorSent != 1)
                return;
            require(composer == "hello", "Enter inserted a newline into the composer");
            key(SDLK_RETURN, SDL_KMOD_SHIFT);
            next();
            break;
        case 8:
            if (composer == "hello")
                return;
            // Nobody moved the caret, so the newline lands in front of the text.
            require(composer == "\nhello" && editorSent == 1,
                    "Shift+Enter did not insert a newline");
            key(SDLK_TAB); // the composer lets Tab through to the notes editor
            key(SDLK_TAB); // which indents instead of moving focus
            next();
            break;
        case 9:
            if (notes == "ab")
                return;
            require(notes == "    ab", "tabIndent editor did not indent with Tab"); // caret at start
            key(SDLK_TAB, SDL_KMOD_CTRL); // still leaves, wrapping around to A
            key(SDLK_RETURN);
            next();
            break;
        case 10:
            if (a != 2)
                return;
            click("a"); // the mouse hands keyboard focus to buttons too
            key(SDLK_SPACE);
            key(SDLK_SPACE, SDL_KMOD_NONE, true);
            next();
            break;
        case 11:
            if (a != 4) // one for the click, one for Space
                return;
            w.close();
            return;
        }
    };
    return app.run();
}
