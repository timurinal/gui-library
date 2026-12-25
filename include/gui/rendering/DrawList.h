#pragma once
#include <gui/core/Color.h>
#include <gui/core/Rect.h>
#include <span>
#include <vector>

namespace gui {
struct DrawCommand {
    Rect pixels;
    Color color;
    Rect clip; // Pixels. Zero size means unclipped.
};

class DrawList {
  public:
    void clear() { commands_.clear(); }
    void fillRect(Rect pixels, Color color, Rect clip = {}) {
        if (pixels.width > 0 && pixels.height > 0)
            commands_.push_back({pixels, color, clip});
    }
    std::span<const DrawCommand> commands() const { return commands_; }

  private:
    std::vector<DrawCommand> commands_;
};
} // namespace gui
