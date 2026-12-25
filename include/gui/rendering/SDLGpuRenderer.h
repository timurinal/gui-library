#pragma once
#include <gui/Window.h>
#include <gui/rendering/Renderer.h>
#include <SDL3/SDL_gpu.h>

namespace gui {
class Compositor;
struct Effects;
// The window must outlive this renderer.
class SDLGpuRenderer final : public Renderer {
  public:
    explicit SDLGpuRenderer(Window& window);
    ~SDLGpuRenderer() override;
    SDLGpuRenderer(const SDLGpuRenderer&) = delete;
    SDLGpuRenderer& operator=(const SDLGpuRenderer&) = delete;
    void render(const DrawList& list, Color background) override;
    void presentBGRA(const void* pixels, Uint32 width, Uint32 height);
    SDL_GPUDevice* device() const { return device_; }
    Compositor& compositor();

  private:
    SDL_Window* window_;
    std::unique_ptr<Compositor> compositor_;
    SDL_GPUDevice* device_;
    SDL_GPUGraphicsPipeline* pipeline_;
    SDL_GPUTexture* surface_{};
    SDL_GPUTransferBuffer* upload_{};
    Uint32 width_{}, height_{};
};
} // namespace gui
