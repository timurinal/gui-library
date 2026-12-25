#pragma once
#include <gui/Viewport.hpp>
namespace gui {
struct ViewportBuffer {
    Framebuffer frame{};
    ~ViewportBuffer();
    ViewportBuffer() = default;
    ViewportBuffer(const ViewportBuffer&) = delete;
    ViewportBuffer& operator=(const ViewportBuffer&) = delete;
    void resize(SDL_GPUDevice*, Uint32, Uint32);
};
} // namespace gui
