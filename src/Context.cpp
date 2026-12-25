#include <algorithm>
#include <gui/Context.h>
#include <cmath>
#include <stdexcept>

namespace gui {
void Canvas::fillRect(Rect rect, Color color) const {
    list.fillRect({origin.x + rect.x * scale, origin.y + rect.y * scale, rect.width * scale,
                   rect.height * scale},
                  color, clip);
}

Canvas Context::manual(float scale, Vec2 origin) {
    if (!(scale > 0 && std::isfinite(scale)))
        throw std::invalid_argument("Canvas scale must be finite and positive");

    origin.y += inset_;
    InputState input = input_;
    input.mouse = {(normalizedMouse_.x * pixels_.x - origin.x) / scale,
                   (normalizedMouse_.y * pixels_.y - origin.y) / scale};
    return {list_, {pixels_.x / scale, (pixels_.y - inset_) / scale}, input, scale, origin};
}

void Context::beginFrame(Vec2 pixels, float displayScale, float topInsetPixels) {
    inset_ = std::clamp(topInsetPixels, 0.f, std::max(0.f, pixels.y));
    list_.clear();
    pixels_ = pixels;
    scale_ = displayScale;
    input_.pressed = input_.released = false;
}

void Context::processEvent(const SDL_Event& event, Vec2 windowSize) {
    auto move = [&](float x, float y) {
        if (windowSize.x > 0 && windowSize.y > 0)
            normalizedMouse_ = {x / windowSize.x, y / windowSize.y};
    };
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        move(event.motion.x, event.motion.y);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        move(event.button.x, event.button.y);
        if (event.button.button == SDL_BUTTON_LEFT) {
            input_.down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (input_.down)
                input_.pressed = true;
            else
                input_.released = true;
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        input_.down = false;
        break;
    }
}
} // namespace gui
