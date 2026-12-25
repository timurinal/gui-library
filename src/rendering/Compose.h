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
};
static_assert(sizeof(Params) == 96);

// Pixels to cover for a command: its rect grown by the blur or shadow extent, cut to its clip.
inline std::optional<Rect> quad(const EffectCommand& c, float extentX, float extentY) {
    Rect q{c.rect.x - extentX, c.rect.y - extentY, c.rect.width + 2 * extentX,
           c.rect.height + 2 * extentY};
    if (c.clip.width > 0 && c.clip.height > 0) {
        const float right = std::min(q.x + q.width, c.clip.x + c.clip.width),
                    bottom = std::min(q.y + q.height, c.clip.y + c.clip.height);
        q.x = std::max(q.x, c.clip.x);
        q.y = std::max(q.y, c.clip.y);
        q.width = right - q.x;
        q.height = bottom - q.y;
    }
    if (q.width <= 0 || q.height <= 0)
        return {};
    return q;
}

template <class Texture>
void compose(const Effects& frame, cairo_surface_t* text, Texture target, Texture scratch,
             Texture overlay, auto upload, auto begin, auto end, auto draw, auto image) {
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
            if (auto q = quad(c, 0, 0))
                draw(part, overlay, *q);
            continue;
        }
        Params p{};
        p.rect = c.rect;
        if (c.kind == EffectCommand::Texture) {
            p.op = 5;
            p.flip = c.flip ? 1 : 0;
            if (auto q = quad(c, 0, 0))
                draw(p, image(c), *q);
            continue;
        }
        auto& l = c.look;
        p.radius = l.radius;
        if (l.shadow.a) {
            p.op = 1;
            p.sigma = l.softness * 0.5f;
            p.rect.x += l.dx;
            p.rect.y += l.dy;
            p.fill = rgba(l.shadow);
            if (auto q = quad(c, 4 * p.sigma + 1, 4 * p.sigma + 1))
                draw(p, overlay, *q);
            p.rect = c.rect;
        }
        if (l.blur > 0) {
            end();
            begin(scratch, true);
            p.op = 2;
            p.sigma = l.blur;
            if (auto q = quad(c, 1, 3 * p.sigma + 2))
                draw(p, target, *q);
            end();
            begin(target, false);
            p.op = 3;
            if (auto q = quad(c, 1, 1))
                draw(p, scratch, *q);
        }
        p.op = 0;
        p.fill = rgba(l.bg);
        p.gradient = rgba(l.gradient.value_or(l.bg));
        p.line = l.line;
        p.border = rgba(l.line > 0 ? l.edge : Color{0, 0, 0, 0});
        if (auto q = quad(c, l.line / 2 + 1, l.line / 2 + 1))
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
