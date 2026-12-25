#pragma once
#include <gui/gui.hpp>
#include <pango/pangocairo.h>

namespace gui {
struct Look {
    Color ink{26, 30, 40}, bg{0, 0, 0, 0}, edge{0, 0, 0, 0}, shadow{0, 0, 0, 0};
    std::optional<Color> gradient;
    float radius = 0, line = 0, font = 15, dx = 0, dy = 0, softness = 0, blur = 0;
    int weight = 400;
    std::string family = "Sans";
    bool center = false, focus = false; // focus draws the default keyboard focus ring
    bool wrap = false;
    void apply(std::string declarations);
    void panel(cairo_t*, Rect) const;
    Vec2 label(cairo_t*, const std::string&, Rect bounds = {}) const;
};
void source(cairo_t*, Color);
} // namespace gui
