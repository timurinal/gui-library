#pragma once
#include "Effects.h"
#include <algorithm>
#include <optional>
namespace gui::detail {
struct Params {
    Rect rect;
    SDL_FColor fill, gradient, border;
    float radius, line, op, sigma;
    float w, h, flip, pad;
    float glass, saturation, pad2, pad3;
};
static_assert(sizeof(Params) == 112);

// Cuts a quad to the command's clip (pixels). Zero clip size means unclipped.
inline std::optional<Rect> clipQuad(Rect q, Rect clip) {
    if (clip.width > 0 && clip.height > 0) {
        const float right = std::min(q.x + q.width, clip.x + clip.width),
                    bottom = std::min(q.y + q.height, clip.y + clip.height);
        q.x = std::max(q.x, clip.x);
        q.y = std::max(q.y, clip.y);
        q.width = right - q.x;
        q.height = bottom - q.y;
    }
    if (q.width <= 0 || q.height <= 0)
        return {};
    return q;
}
// Grows a rect by its filter extent and cuts it to the clip.
inline std::optional<Rect> grow(Rect base, float extentX, float extentY, Rect clip) {
    return clipQuad({base.x - extentX, base.y - extentY, base.width + 2 * extentX,
                     base.height + 2 * extentY},
                    clip);
}

template <class Texture>
void compose(const Effects& frame, cairo_surface_t* text, Texture target, Texture scratch,
             Texture overlay, Texture blurred, auto upload, auto begin, auto end, auto draw,
             auto image) {
    const int width = cairo_image_surface_get_width(text),
              height = cairo_image_surface_get_height(text);
    auto rgba = [](Color c) {
        return SDL_FColor{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
    };
    Params layer{};
    layer.rect = {0, 0, float(width), float(height)};
    layer.op = 4;
    const bool separate = std::ranges::any_of(
        frame.commands, [](const auto& c) { return c.kind == EffectCommand::Overlay; });
    auto* pixels = cairo_image_surface_get_data(text);
    if (!separate)
        upload(pixels, layer.rect);
    begin(target, true);
    for (const auto& c : frame.commands) {
        if (c.kind == EffectCommand::Overlay) {
            upload(c.pixels.data(), c.rect);
            begin(target, false);
            auto part = layer;
            part.rect = c.rect;
            if (auto q = clipQuad(c.rect, c.clip))
                draw(part, overlay, *q);
            continue;
        }
        Params p{};
        p.rect = c.rect;
        if (c.kind == EffectCommand::Texture) {
            p.op = 5;
            p.flip = c.flip ? 1 : 0;
            if (auto q = clipQuad(c.rect, c.clip))
                draw(p, image(c), *q);
            continue;
        }
        auto& l = c.look;
        p.radius = l.radius;
        p.glass = l.glass;
        p.saturation = l.saturation;
        // Later shadow layers paint underneath earlier ones, as in CSS.
        for (auto it = l.shadows.rbegin(); it != l.shadows.rend(); ++it) {
            const auto& shadow = *it;
            if (!shadow.color.a)
                continue;
            p.op = 1;
            p.sigma = shadow.softness * 0.5f;
            Rect shifted{c.rect.x + shadow.dx, c.rect.y + shadow.dy, c.rect.width, c.rect.height};
            p.rect = shifted;
            p.fill = rgba(shadow.color);
            if (auto q = grow(shifted, 4 * p.sigma + 1, 4 * p.sigma + 1, c.clip))
                draw(p, overlay, *q);
        }
        p.rect = c.rect;
        if (l.glass > 0) {
            // Liquid glass: blur the backdrop into a scratch surface, then draw the
            // refracting, rim-lit glass body over it.
            if (l.blur > 0) {
                end();
                begin(scratch, true);
                p.op = 2;
                p.sigma = l.blur;
                if (auto q = grow(c.rect, 2, 3.2f * p.sigma + 2, c.clip))
                    draw(p, target, *q);
                end();
                begin(blurred, true);
                p.op = 7;
                if (auto q = grow(c.rect, 2, 3.2f * p.sigma + 2, c.clip))
                    draw(p, scratch, *q);
                end();
                begin(target, false);
            }
            p.op = 6;
            p.fill = rgba(l.bg);
            p.gradient = rgba(l.gradient.value_or(l.bg));
            p.line = l.line;
            p.border = rgba(l.line > 0 ? l.edge : Color{0, 0, 0, 0});
            if (auto q = grow(c.rect, l.line / 2 + 1, l.line / 2 + 1, c.clip))
                draw(p, blurred, *q);
            continue;
        }
        if (l.blur > 0) {
            end();
            begin(scratch, true);
            p.op = 2;
            p.sigma = l.blur;
            if (auto q = grow(c.rect, 2, 3.2f * p.sigma + 2, c.clip))
                draw(p, target, *q);
            end();
            begin(target, false);
            p.op = 3;
            if (auto q = grow(c.rect, 2, 2, c.clip))
                draw(p, scratch, *q);
        }
        p.op = 0;
        p.fill = rgba(l.bg);
        p.gradient = rgba(l.gradient.value_or(l.bg));
        p.line = l.line;
        p.border = rgba(l.line > 0 ? l.edge : Color{0, 0, 0, 0});
        if (auto q = grow(c.rect, l.line / 2 + 1, l.line / 2 + 1, c.clip))
            draw(p, overlay, *q);
    }
    if (separate) {
        upload(pixels, layer.rect);
        begin(target, false);
    }
    draw(layer, overlay, layer.rect);
    end();
}
} // namespace gui::detail
