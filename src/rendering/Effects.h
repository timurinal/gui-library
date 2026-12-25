#pragma once
#include "../Appearance.h"

namespace gui {
struct EffectCommand {
    enum Kind { Panel, Overlay, Texture } kind = Panel;
    Rect rect;
    Look look;
    SDL_GPUTexture* texture{};
    Uint32 glTexture{};
    bool flip{};
    std::vector<Uint32> pixels;
    Rect clip; // Pixels. Zero size means unclipped.
};
struct Effects {
    std::vector<EffectCommand> commands;
    std::vector<Rect> ink;
    // Pixels. Zero size means unclipped. Panels and text drawn while it is set are clipped.
    Rect clip;
    void panel(cairo_t*, Rect, const Look&);
    void flush(cairo_t*);
    static Effects* get(cairo_t*);
    void attach(cairo_t*);
};
class Compositor {
    SDL_GPUDevice* device;
    SDL_GPUGraphicsPipeline* pipeline{};
    SDL_GPUSampler* sampler{};
    SDL_GPUTexture *target{}, *scratch{}, *overlay{}, *blurred{};
    SDL_GPUTransferBuffer* staging{};
    Uint32 width{}, height{};
    void resize(Uint32, Uint32);

  public:
    explicit Compositor(SDL_GPUDevice*);
    ~Compositor();
    void present(SDL_Window*, const Effects&, cairo_surface_t*);
    void capture(cairo_surface_t*);
};
} // namespace gui
