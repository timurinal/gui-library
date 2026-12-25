#include "rendering/Effects.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <charconv>

namespace gui {
void source(cairo_t* cr, Color c) {
    cairo_set_source_rgba(cr, c.r / 255., c.g / 255., c.b / 255., c.a / 255.);
}
namespace {
std::string trim(std::string s) {
    auto first = s.find_first_not_of(" \t\n\r");
    if (first == s.npos)
        return {};
    return s.substr(first, s.find_last_not_of(" \t\n\r") - first + 1);
}
Color color(std::string s) {
    if (s == "transparent")
        return {0, 0, 0, 0};
    if (s.size() == 4 && s.front() == '#')
        s = std::string("#") + s[1] + s[1] + s[2] + s[2] + s[3] + s[3];
    unsigned n = 0;
    if ((s.size() != 7 && s.size() != 9) || s.front() != '#' ||
        std::from_chars(s.data() + 1, s.data() + s.size(), n, 16).ptr != s.data() + s.size())
        throw std::invalid_argument("Expected hex color: " + s);
    if (s.size() == 7)
        n = n * 256 + 255;
    return {Uint8(n >> 24), Uint8(n >> 16), Uint8(n >> 8), Uint8(n)};
}
float number(std::string s) {
    size_t pos = 0;
    float x = std::stof(s, &pos);
    if (!std::isfinite(x) || (pos < s.size() && s.substr(pos) != "px"))
        throw std::invalid_argument("Invalid length " + s);
    return std::clamp(x, -4096.f, 4096.f);
}
} // namespace
void Look::apply(std::string declarations) {
    std::istringstream rules(declarations);
    for (std::string rule; std::getline(rules, rule, ';');) {
        if (trim(rule).empty())
            continue;
        auto i = rule.find(':');
        auto key = trim(rule.substr(0, i)), v = trim(rule.substr(i + 1));
        std::istringstream parts(v);
        std::string a, b, c, d;
        parts >> a >> b >> c >> d;
        if (key == "color")
            ink = color(v);
        else if (key == "background") {
            if (v.starts_with("linear-gradient(")) {
                auto comma = v.find(',');
                bg = color(trim(v.substr(16, comma - 16)));
                gradient = color(trim(v.substr(comma + 1, v.size() - comma - 2)));
            } else {
                bg = color(v);
                gradient.reset();
            }
        } else if (key == "font-size")
            font = std::max(1.f, number(v));
        else if (key == "font-weight")
            weight = int(number(v));
        else if (key == "font-family")
            family = v;
        else if (key == "text-align")
            center = v == "center";
        else if (key == "border-radius")
            radius = std::max(0.f, number(v));
        else if (key == "border") {
            line = std::max(0.f, number(a));
            edge = color(c);
        } else if (key == "box-shadow") {
            dx = number(a);
            dy = number(b);
            softness = std::clamp(number(c), 0.f, 80.f);
            shadow = color(d);
        } else if (key == "backdrop-filter" && v.starts_with("blur("))
            blur = std::clamp(number(v.substr(5, v.size() - 6)), 0.f, 80.f);
        else
            throw std::invalid_argument("Unknown style: " + rule);
    }
}
void Look::panel(cairo_t* cr, Rect r) const {
    auto* effects = Effects::get(cr);
    effects->panel(cr, r, *this);
    if (focus) {
        // The ring sits outside the widget, so focusing never shifts layout.
        Look ring;
        ring.line = 2;
        ring.edge = {83, 93, 218};
        ring.radius = radius + 3;
        effects->panel(cr, {r.x - 3, r.y - 3, r.width + 6, r.height + 6}, ring);
    }
}
Vec2 Look::label(cairo_t* cr, const std::string& s, Rect r) const {
    auto* layout = pango_cairo_create_layout(cr);
    auto* desc = pango_font_description_new();
    pango_font_description_set_family(desc, family.c_str());
    pango_font_description_set_absolute_size(desc, font * PANGO_SCALE);
    pango_font_description_set_weight(desc, PangoWeight(weight));
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
    pango_layout_set_text(layout, s.c_str(), -1);
    if (r.width > 0) {
        pango_layout_set_width(layout, int(r.width * PANGO_SCALE));
        if (wrap)
            pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
        else
            pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
        if (center)
            pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
    }
    int w, h;
    pango_layout_get_pixel_size(layout, &w, &h);
    if (r.width > 0 && r.height > 0) {
        Effects::get(cr)->ink.push_back(r);
        cairo_save(cr);
        cairo_rectangle(cr, r.x, r.y, r.width, r.height);
        cairo_clip(cr);
        source(cr, ink);
        cairo_move_to(cr, r.x, r.y + (r.height - h) / 2);
        pango_cairo_show_layout(cr, layout);
        cairo_restore(cr);
    }
    g_object_unref(layout);
    return {float(w), float(h)};
}
} // namespace gui
