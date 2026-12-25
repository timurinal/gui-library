#pragma once
#include "../Decorations.h"
#include <SDL3/SDL.h>
#include <string>
#include <vector>

namespace gui {
struct TitleBar {
    struct Button {
        char action;
        Rect bounds;
    };
    std::vector<Button> buttons;
    DrawList image;
    float height{};
    virtual ~TitleBar() = default;
    virtual void update(SDL_Window*, int width, float scale, char hover, char pressed) = 0;
    void raster(const Uint32* pixels, int width, int height, int stride);
};
std::unique_ptr<TitleBar> gtkBar();
std::unique_ptr<TitleBar> plasmaBar();
} // namespace gui
