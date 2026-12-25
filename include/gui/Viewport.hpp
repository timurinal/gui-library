#pragma once
#include <string>
#include <functional>
#include <gui/Gui.h>
#include <span>
#include <memory>

namespace gui {
class OpenGLSurface;
#ifdef GUI_OPENGL
// Application-owned. Keep a compatible context current during rendering
// and destruction. The application presents the window after drawing.
class OpenGLSurface {
    struct State;
    std::unique_ptr<State> state;
    friend struct View;

  public:
    OpenGLSurface();
    ~OpenGLSurface();
    OpenGLSurface(const OpenGLSurface&) = delete;
    OpenGLSurface& operator=(const OpenGLSurface&) = delete;
};
#endif

// A target owned by the current window. Valid only during the callback.
// For SDL GPU submit to device before returning. On OpenGL surfaces, device
// and texture are null. Render into glTexture or use upload() for CPU pixels.
struct Framebuffer {
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;
    SDL_GPUDevice* device{};
    SDL_GPUTexture* texture{};
    Uint32 glTexture{}; // Borrowed GL_TEXTURE_2D, RGBA8. Zero for SDL GPU.
    Uint32 width{}, height{};
    InputState input;
    bool hovered{};
    void upload(std::span<const std::byte> rgba, size_t rowPitch = 0) const;
    void upload(const std::function<void(std::span<std::byte>)>& writeRGBA) const;

  private:
    Framebuffer() = default;
    mutable SDL_GPUTransferBuffer* transfer_{};
    friend struct ViewportBuffer;
};
struct ViewportOptions {
    Size width = Size::Fill(), height = Size::Fill();
    bool flipY = false;
    bool continuous = false;
};
void Viewport(std::string id, std::function<void(const Framebuffer&)> draw,
              ViewportOptions options = {});
SDL_GPUDevice* CurrentDevice();
void Image(SDL_GPUTexture* texture, ViewportOptions options = {});
} // namespace gui
