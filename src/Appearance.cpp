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
std::vector<std::string> commas(const std::string& s) {
    std::vector<std::string> parts;
    int depth = 0;
    size_t start = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '(')
            ++depth;
        else if (s[i] == ')')
            --depth;
        else if (s[i] == ',' && depth == 0) {
            parts.push_back(trim(s.substr(start, i - start)));
            start = i + 1;
        }
    }
    parts.push_back(trim(s.substr(start)));
    return parts;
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
        if (key == "color") {
            ink = color(v);
            setMask |= MaskInk;
        } else if (key == "background") {
            if (v.starts_with("linear-gradient(")) {
                auto comma = v.find(',');
                bg = color(trim(v.substr(16, comma - 16)));
                gradient = color(trim(v.substr(comma + 1, v.size() - comma - 2)));
            } else {
                bg = color(v);
                gradient.reset();
            }
            setMask |= MaskBg;
        } else if (key == "font-size") {
            font = std::max(1.f, number(v));
        } else if (key == "font-weight") {
            weight = int(number(v));
        } else if (key == "font-family") {
            family = v;
        } else if (key == "text-align") {
            center = v == "center";
        } else if (key == "border-radius") {
            radius = std::max(0.f, number(v));
            setMask |= MaskRadius;
        } else if (key == "border") {
            line = std::max(0.f, number(a));
            edge = color(c);
            setMask |= MaskBorder;
        } else if (key == "box-shadow") {
            // A comma-separated list of outer shadows; later layers paint underneath.
            shadows.clear();
            for (auto& layer : commas(v)) {
                std::istringstream tok(layer);
                std::vector<std::string> t;
                for (std::string word; tok >> word;)
                    t.push_back(word);
                if (t.size() < 3)
                    throw std::invalid_argument("Invalid box-shadow: " + rule);
                Shadow shadow;
                size_t at = 0;
                shadow.dx = number(t[at++]);
                shadow.dy = number(t[at++]);
                shadow.softness = std::clamp(number(t[at++]), 0.f, 120.f);
                if (at < t.size() && t[at].starts_with("#"))
                    shadow.color = color(t[at]);
                else if (at + 1 < t.size())
                    shadow.color = color(t[at + 1]); // skip an optional spread
                shadows.push_back(shadow);
            }
            setMask |= MaskShadow;
        } else if (key == "backdrop-filter") {
            // blur(Npx) and saturate(X) in any order.
            auto blurAt = v.find("blur(");
            if (blurAt != v.npos) {
                auto close = v.find(')', blurAt);
                if (close == v.npos)
                    throw std::invalid_argument("Invalid backdrop-filter: " + rule);
                blur = std::clamp(number(v.substr(blurAt + 5, close - blurAt - 5)), 0.f, 120.f);
            }
            auto satAt = v.find("saturate(");
            if (satAt != v.npos) {
                auto close = v.find(')', satAt);
                if (close == v.npos)
                    throw std::invalid_argument("Invalid backdrop-filter: " + rule);
                saturation = std::clamp(std::stof(v.substr(satAt + 9, close - satAt - 9)), 0.f, 4.f);
            }
            setMask |= MaskBlur;
        } else if (key == "glass") {
            if (v == "liquid")
                glass = 1;
            else
                glass = std::clamp(std::stof(v), 0.f, 2.f);
            setMask |= MaskGlass;
        } else if (key == "opacity") {
            opacity = std::clamp(std::stof(v), 0.f, 1.f);
            setMask |= MaskOpacity;
        } else
            throw std::invalid_argument("Unknown style: " + rule);
    }
}
bool Look::hasShadow() const {
    for (const auto& s : shadows)
        if (s.color.a)
            return true;
    return false;
}
Look Look::withOpacity() const {
    if (opacity >= 1)
        return *this;
    Look faded = *this;
    auto fade = [&](Color& c) { c.a = Uint8(std::lround(c.a * opacity)); };
    fade(faded.ink);
    fade(faded.bg);
    fade(faded.edge);
    if (faded.gradient)
        fade(*faded.gradient);
    for (auto& s : faded.shadows)
        fade(s.color);
    faded.opacity = 1;
    return faded;
}
void Look::panel(cairo_t* cr, Rect r) const {
    auto* effects = Effects::get(cr);
    effects->panel(cr, r, withOpacity());
    if (focus) {
        // The ring sits outside the widget, so focusing never shifts layout.
        Look ring;
        ring.line = 2;
        ring.edge = {83, 93, 218};
        ring.radius = radius + 3;
        ring.opacity = opacity;
        effects->panel(cr, {r.x - 3, r.y - 3, r.width + 6, r.height + 6}, ring);
    }
}
Vec2 Look::label(cairo_t* cr, const std::string& s, Rect r) const {
    Color ink = this->ink;
    ink.a = Uint8(std::lround(ink.a * opacity));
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
