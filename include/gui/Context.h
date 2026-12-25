#pragma once
#include <gui/InputState.h>
#include <gui/rendering/DrawList.h>
#include <SDL3/SDL_events.h>

namespace gui {
struct Layout;
// Frame-local view. Origin is in physical pixels, scale is pixels per unit.
struct Canvas {
    DrawList& list;
    Vec2 size;
    InputState input;
    float scale;
    Vec2 origin;
    Rect clip; // Pixels. Zero size means unclipped.

    void fillRect(Rect rect, Color color) const;
    // Measures a tree for a given available width, or unconstrained when width
    // is negative, without arranging or painting. Call layout() to paint.
    Vec2 measure(Layout& root, float width = -1) const;
    // Arranges and paints. Returns the root's measured size.
    Vec2 layout(Layout root) const;
};

class Context {
  public:
    void beginFrame(Vec2 pixels, float displayScale, float topInsetPixels = 0);
    void processEvent(const SDL_Event& event, Vec2 windowSize);
    Canvas automatic() { return manual(scale_); }
    Canvas manual(float scale = 1, Vec2 origin = {});
    const DrawList& drawList() const { return list_; }

  private:
    DrawList list_;
    Vec2 pixels_{};
    float inset_{};
    float scale_{1};
    InputState input_{};
    Vec2 normalizedMouse_{};
};
} // namespace gui
