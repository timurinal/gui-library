#pragma once
#include <gui/gui.hpp>
#include <pango/pangocairo.h>
#include <cstdint>

namespace gui {
struct Shadow {
    float dx = 0, dy = 0, softness = 0;
    Color color{};
    bool operator==(const Shadow&) const = default;
};
// Bitmask of properties set by Look::apply, for keyframes and transitions.
enum LookMask : std::uint32_t {
    MaskInk = 1 << 0,
    MaskBg = 1 << 1,
    MaskBorder = 1 << 2,
    MaskRadius = 1 << 3,
    MaskShadow = 1 << 4,
    MaskBlur = 1 << 5,
    MaskGlass = 1 << 6,
    MaskOpacity = 1 << 7,
};
struct Look {
    Color ink{26, 30, 40}, bg{0, 0, 0, 0}, edge{0, 0, 0, 0};
    std::optional<Color> gradient;
    std::vector<Shadow> shadows;
    float radius = 0, line = 0, font = 15, blur = 0;
    float opacity = 1;
    float glass = 0;      // liquid glass strength, 0 is off
    float saturation = 1; // backdrop saturation for blur and glass
    int weight = 400;
    std::string family = "Sans";
    bool center = false, focus = false; // focus draws the default keyboard focus ring
    bool wrap = false;
    std::uint32_t setMask = 0;
    void apply(std::string declarations);
    void panel(cairo_t*, Rect) const;
    Vec2 label(cairo_t*, const std::string&, Rect bounds = {}) const;
    // Copy with opacity folded into the alpha of every colour this look paints.
    Look withOpacity() const;
    bool hasShadow() const;
};
void source(cairo_t*, Color);
} // namespace gui
