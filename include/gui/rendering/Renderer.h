#pragma once
#include <gui/rendering/DrawList.h>

namespace gui {
class Renderer {
  public:
    virtual ~Renderer() = default;
    virtual void render(const DrawList& list, Color background) = 0;
};
} // namespace gui
