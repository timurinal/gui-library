#pragma once
#include "Effects.h"
#include <algorithm>
namespace gui::detail {
struct Params {
    Rect rect;
    SDL_FColor fill, gradient, border;
    float radius, line, op, sigma;
    float w, h, flip, pad;
};
static_assert(sizeof(Params) == 96);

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
            draw(part, overlay);
            continue;
        }
        Params p{};
        p.rect = c.rect;
        if (c.kind == EffectCommand::Texture) {
            p.op = 5;
            p.flip = c.flip ? 1 : 0;
            draw(p, image(c));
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
            draw(p, overlay, 4 * p.sigma + 1, 4 * p.sigma + 1);
            p.rect = c.rect;
        }
        if (l.blur > 0) {
            end();
            begin(scratch, true);
            p.op = 2;
            p.sigma = l.blur;
            draw(p, target, 1, 3 * p.sigma + 2);
            end();
            begin(target, false);
            p.op = 3;
            draw(p, scratch, 1, 1);
        }
        p.op = 0;
        p.fill = rgba(l.bg);
        p.gradient = rgba(l.gradient.value_or(l.bg));
        p.line = l.line;
        p.border = rgba(l.line > 0 ? l.edge : Color{0, 0, 0, 0});
        draw(p, overlay, l.line / 2 + 1, l.line / 2 + 1);
    }
    if (separate) {
        upload(pixels, layer.rect);
        begin(target, false);
    }
    draw(layer, overlay);
    end();
}
} // namespace gui::detail
