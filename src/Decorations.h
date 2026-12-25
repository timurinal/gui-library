#pragma once
#include <gui/Window.h>
#include <gui/Context.h>

namespace gui {
class Decorations {
  public:
    virtual ~Decorations() = default;
    virtual float prepare(float scale) = 0;
    virtual bool handle(const SDL_Event&) { return false; }
    virtual void draw(Canvas) {}
};
std::unique_ptr<Decorations> createDecorations(SDL_Window*);
} // namespace gui
