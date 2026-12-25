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
    app.setStyleSheet(R"(
        Segment {color:#555555}
        SegmentActive {color:#111111}
        SegmentIndicator {background:#dddddd;border-radius:8}
    )");
    auto w = app.createWindow("Controls", {.width = 460, .height = 420});
    std::string model = "gpt-5.4";
    const std::vector<std::string> segments{"One", "Two", "Three"};
    int changed = 0, cards = 0, segment = 0, segmentChanges = 0;
    w.update += [&] {
        Column({.width = Fill(), .height = Fill(), .padding = 16, .gap = 12}, [&] {
            Row({.gap = 8}, [&] {
                if (Select(model, {"gpt-5.4", "gpt-5.4-mini", "local"},
                           {.width = Fixed(170), .height = Fixed(36), .id = "model"}))
                    ++changed;
                Text(model, {.width = Fill(), .height = Fixed(36)});
            });
            if (Clickable("card", {.width = Fixed(230), .height = Fixed(64), .padding = 10,
                                   .className = "card"},
                          [&] { Text("Assistant card", {.width = Fill()}); }))
                ++cards;
            if (Clickable("off", {.width = Fixed(230), .height = Fixed(40), .className = "card",
                                  .disabled = true},
                          [&] { Text("Disabled card", {.width = Fill()}); }))
                ++cards;
            if (Segmented("seg", segment, segments, {.height = Fixed(32), .padding = 10, .gap = 6}))
                ++segmentChanges;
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
    auto click = [&](const std::string& id) {
        auto r = w.bounds(id).value();
        clickAt(r.x + r.width / 2, r.y + r.height / 2);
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
        case 0: // open the dropdown with the mouse and pick the second option
            if (!settle())
                return;
            require(w.bounds("model").has_value() && w.bounds("card").has_value(),
                    "Select or Clickable is missing a target");
            require(!w.bounds("off").has_value(), "Disabled clickable is in the target list");
            require(!w.bounds("select.model.1").has_value(), "Dropdown starts open");
            click("model");
            next();
            break;
        case 1:
            if (!settle())
                return;
            require(w.bounds("select.model.1").has_value() && w.bounds("select.model.2").has_value(),
                    "Dropdown popup did not open");
            w.saveFrame("dropdown.png");
            click("select.model.1");
            next();
            break;
        case 2:
            if (changed < 1)
                return;
            if (!settle())
                return;
            require(model == "gpt-5.4-mini" && changed == 1, "Mouse selection failed");
            require(!w.bounds("select.model.1").has_value(), "Dropdown stayed open");
            // Keyboard: Tab reaches the Select, Return opens, Down moves, Return picks.
            key(SDLK_TAB);
            key(SDLK_RETURN);
            next();
            break;
        case 3:
            if (!settle())
                return;
            require(w.bounds("select.model.0").has_value(), "Return did not open the dropdown");
            key(SDLK_DOWN);
            key(SDLK_RETURN);
            next();
            break;
        case 4:
            if (changed < 2)
                return;
            if (!settle())
                return;
            require(model == "local" && changed == 2, "Keyboard selection failed");
            key(SDLK_RETURN); // focus is still on the Select: reopen
            next();
            break;
        case 5:
            if (!settle())
                return;
            require(w.bounds("select.model.0").has_value(), "Dropdown did not reopen from keyboard");
            key(SDLK_ESCAPE);
            next();
            break;
        case 6:
            if (!settle())
                return;
            require(!w.bounds("select.model.0").has_value() && model == "local",
                    "Escape did not close the dropdown without changing the value");
            key(SDLK_TAB); // from the Select to the card (disabled card is skipped)
            key(SDLK_RETURN);
            next();
            break;
        case 7:
            if (!settle())
                return;
            require(cards == 1, "Clickable did not activate from the keyboard");
            click("card");
            next();
            break;
        case 8:
            if (cards < 2)
                return;
            if (!settle())
                return;
            click("seg.2");
            next();
            break;
        case 9:
            if (segmentChanges < 1)
                return;
            if (!settle())
                return;
            require(segment == 2 && segmentChanges == 1, "Segmented click did not select");
            w.saveFrame("segmented.png");
            w.focus("seg.1");
            key(SDLK_RETURN);
            next();
            break;
        case 10:
            if (segmentChanges < 2)
                return;
            if (!settle())
                return;
            require(segment == 1 && segmentChanges == 2, "Segmented keyboard select failed");
            w.close();
            return;
        }
    };
    return app.run();
}
