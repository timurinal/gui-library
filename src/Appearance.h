#pragma once
#include <gui/gui.hpp>
#include <pango/pangocairo.h>
#include <cstdint>
#include <map>

namespace gui {
struct Shadow {
    float dx = 0, dy = 0, softness = 0;
    Color color{};
    bool operator==(const Shadow& o) const {
        return dx == o.dx && dy == o.dy && softness == o.softness && color.r == o.color.r &&
               color.g == o.color.g && color.b == o.color.b && color.a == o.color.a;
    }
};
struct Easing {
    enum Kind { Linear, Ease, EaseIn, EaseOut, EaseInOut, Bezier } kind = Ease;
    float x1 = 0.25f, y1 = 0.1f, x2 = 0.25f, y2 = 1.f;
    float operator()(float t) const;
};
struct TransitionSpec {
    std::string property; // "all" or a CSS property name
    float duration = 0, delay = 0; // milliseconds
    Easing easing;
};
struct AnimationSpec {
    bool set = false;
    std::string name;
    float duration = 0, delay = 0; // milliseconds
    Easing easing;
    int iterations = 1; // -1 repeats forever
    bool alternate = false;
    bool forwards = false;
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
    MaskFont = 1 << 8,
    MaskWeight = 1 << 9,
    MaskFamily = 1 << 10,
    MaskCenter = 1 << 11,
    MaskTransitions = 1 << 12,
    MaskAnimation = 1 << 13,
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
    std::vector<TransitionSpec> transitions;
    AnimationSpec animation;
    void apply(std::string declarations);
    void panel(cairo_t*, Rect) const;
    Vec2 label(cairo_t*, const std::string&, Rect bounds = {}) const;
    // Copy with opacity folded into the alpha of every colour this look paints.
    Look withOpacity() const;
    bool hasShadow() const;
};
struct KeyframeStop {
    float offset = 0;
    Look look;
};
void source(cairo_t*, Color);
// Interpolates between two looks for one animatable property bit (LookMask).
bool lookDiffers(const Look& a, const Look& b, std::uint32_t prop);
void copyLookProp(Look& dst, const Look& src, std::uint32_t prop);
Look mixLookProp(const Look& a, const Look& b, std::uint32_t prop, float t);
// Named @keyframes blocks, each sorted by offset.
struct Keyframes {
    std::map<std::string, std::vector<KeyframeStop>> sets;
};
// Removes @keyframes blocks from a stylesheet and returns them.
Keyframes parseKeyframes(std::string& sheet);
// Applies every declaration recorded in src onto dst.
void mergeLook(Look& dst, const Look& src);
// A stylesheet parsed once into rules bucketed by widget type, class and id.
// State rules (:hover, :active, :focus) are kept separately per bucket.
struct StyleSheetData {
    struct StateRule {
        Look look;
        bool hover = false, active = false, focus = false;
    };
    Keyframes keyframes;
    std::map<std::string, std::vector<Look>> typeRules, classRules, idRules;
    std::map<std::string, std::vector<StateRule>> typeStates, classStates, idStates;
};
std::shared_ptr<const StyleSheetData> compileStyleSheet(std::string sheet);
} // namespace gui
