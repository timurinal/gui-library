#pragma once
#include "Appearance.h"
#include <SDL3/SDL.h>

namespace gui {
struct Editor {
    struct Snapshot {
        std::string text;
        int cursor;
    };
    std::vector<Snapshot> undo, redo;
    int cursor = 0, anchor = 0;
    double scroll = 0, pan = 0;
    bool reveal = true, drag = false;
    // Caret blink timing: last input/focus time and prior focus state.
    double caretEpoch = 0;
    bool wasFocused = false;
    // Widgets describe their field here before events are classified.
    bool multiline = false, submitOnEnter = false, tabIndent = false;
    struct Event {
        SDL_Keycode key{};
        SDL_Keymod mod{};
        std::string insert;
        std::optional<Vec2> point;
        bool extend = false;
    };
    std::vector<Event> events;
    // Records the next caret blink toggle time in wakeAt when focused in an
    // active window.
    void paint(cairo_t*, Rect, Look, std::string&, std::string placeholder, bool focused,
               bool multiline, bool wrap, bool numbers, double now, bool windowActive,
               double& wakeAt);
};
} // namespace gui
