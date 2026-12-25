#include "Effects.h"
#include <algorithm>
#include <cmath>

namespace gui {
namespace {
cairo_user_data_key_t key;
}
void Effects::attach(cairo_t* cr) {
    if (cairo_set_user_data(cr, &key, this, nullptr) != CAIRO_STATUS_SUCCESS)
        throw std::bad_alloc();
}
Effects* Effects::get(cairo_t* cr) { return static_cast<Effects*>(cairo_get_user_data(cr, &key)); }
// CPU text is composited at the next overlapping GPU layer, preserving painter order.
void Effects::flush(cairo_t* cr) {
    if (ink.empty())
        return;
    auto* surface = cairo_get_target(cr);
    cairo_surface_flush(surface);
    auto* pixels = reinterpret_cast<Uint32*>(cairo_image_surface_get_data(surface));
    const int w = cairo_image_surface_get_width(surface),
              h = cairo_image_surface_get_height(surface);
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    int left = w, right = 0, top = h, bottom = 0;
    for (auto r : ink) {
        left = std::min(left, std::max(0, int(std::floor(r.x * m.xx)) - 1));
        top = std::min(top, std::max(0, int(std::floor(r.y * m.yy)) - 1));
        right = std::max(right, std::min(w, int(std::ceil((r.x + r.width) * m.xx)) + 1));
        bottom = std::max(bottom, std::min(h, int(std::ceil((r.y + r.height) * m.yy)) + 1));
    }
    // Text outside the clip was never painted, so leave it out of the overlay.
    if (clip.width > 0 && clip.height > 0) {
        left = std::max(left, int(std::floor(clip.x)));
        top = std::max(top, int(std::floor(clip.y)));
        right = std::min(right, int(std::ceil(clip.x + clip.width)));
        bottom = std::min(bottom, int(std::ceil(clip.y + clip.height)));
    }
    if (right > left && bottom > top) {
        auto& c = commands.emplace_back();
        c.kind = EffectCommand::Overlay;
        c.rect = {float(left), float(top), float(right - left), float(bottom - top)};
        c.clip = clip;
        c.pixels.reserve(size_t(right - left) * (bottom - top));
        for (int y = top; y < bottom; y++)
            c.pixels.insert(c.pixels.end(), pixels + y * w + left, pixels + y * w + right);
    }
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_identity_matrix(cr);
    cairo_rectangle(cr, left, top, right - left, bottom - top);
    cairo_fill(cr);
    cairo_restore(cr);
    ink.clear();
}
void Effects::panel(cairo_t* cr, Rect r, const Look& look) {
    if (r.width <= 0 || r.height <= 0 || look.opacity <= 0)
        return;
    if (!look.bg.a && !look.gradient && !look.hasShadow() && look.line <= 0 && look.blur <= 0 &&
        look.glass <= 0)
        return;
    bool blur = look.blur > 0 || look.glass > 0;
    float blurSigma = look.blur > 0 ? look.blur : 18.f;
    float margin = std::max(look.line / 2, blur ? blurSigma * 3.2f : 0.f);
    for (const auto& shadow : look.shadows)
        if (shadow.color.a)
            margin = std::max(margin, shadow.softness * 2 +
                                          std::max(std::abs(shadow.dx), std::abs(shadow.dy)));
    if (std::ranges::any_of(ink, [&](Rect i) {
            return i.x < r.x + r.width + margin && r.x < i.x + i.width + margin &&
                   i.y < r.y + r.height + margin && r.y < i.y + i.height + margin;
        }))
        flush(cr);
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    float s = m.xx;
    auto& c = commands.emplace_back();
    c.rect = {r.x * s, r.y * s, r.width * s, r.height * s};
    c.clip = clip;
    c.look = look;
    auto& l = c.look;
    l.radius *= s;
    l.line *= s;
    l.blur = blur ? blurSigma * s : 0;
    for (auto& shadow : l.shadows) {
        shadow.dx *= s;
        shadow.dy *= s;
        shadow.softness *= s;
    }
}
} // namespace gui
