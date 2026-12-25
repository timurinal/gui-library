#pragma once
#include <gui/Viewport.hpp>
#include "Effects.h"
#include <map>
namespace gui {
struct OpenGLSurface::State {
    struct Texture {
        Uint32 name{}, w{}, h{};
        bool used{};
        void resize(Uint32, Uint32);
        ~Texture();
    };
    std::map<std::string, Texture> viewports;
    Texture target, scratch, overlay, blurred;
    Uint32 program{}, vao{}, ubo{}, fbo{}, sampler{};
    int bounds{};
    State();
    ~State();
    Uint32 viewport(const std::string&, Uint32, Uint32);
    void present(const Effects&, cairo_surface_t*);
    void capture(cairo_surface_t*);
};
void uploadGL(const Framebuffer&, const std::function<void(std::span<std::byte>)>&);
} // namespace gui
