#include <gui/gui.hpp>
#include <SDL3/SDL_main.h>
#include <epoxy/gl.h>
#include <cairo.h>
#include <stdexcept>

static void require(bool value) {
    if (!value)
        throw std::runtime_error("OpenGL viewport check failed");
}
int main(int, char**) {
    gui::App app;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GLContext context{};
    {
        gui::OpenGLSurface surface;
        auto window = app.createWindow("GL surface", {.openGL = &surface});
        context = SDL_GL_CreateContext(window.nativeHandle());
        require(context && !window.gpuDevice());
        GLuint fbo;
        glGenFramebuffers(1, &fbo);
        int frame = 0;
        Uint32 width = 0;
        window.update += [&] {
            gui::Viewport(
                "scene",
                [&](const gui::Framebuffer& target) {
                    require(!target.device && !target.texture && glIsTexture(target.glTexture));
                    require(!gui::CurrentDevice());
                    if (frame == 1)
                        require(width != target.width);
                    width = target.width;
                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                           target.glTexture, 0);
                    require(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
                    glDisable(GL_SCISSOR_TEST);
                    if (frame == 0) {
                        glClearColor(1, 0, 0, 1);
                        glClear(GL_COLOR_BUFFER_BIT);
                    } else {
                        target.upload([](std::span<std::byte> bytes) {
                            for (size_t i = 0; i < bytes.size(); i += 4) {
                                bytes[i] = bytes[i + 2] = std::byte{0};
                                bytes[i + 1] = bytes[i + 3] = std::byte{255};
                            }
                        });
                    }
                    glEnable(GL_SCISSOR_TEST);
                    glScissor(0, 0, 1, 1);
                    glViewport(1, 2, 3, 4);
                },
                {.width = gui::Fixed(frame == 0 ? 100 : 125), .height = gui::Fixed(96)});
        };
        window.afterDraw += [&] {
            require(context == SDL_GL_GetCurrentContext() && glIsEnabled(GL_SCISSOR_TEST));
            GLint viewport[4], bound;
            glGetIntegerv(GL_VIEWPORT, viewport);
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &bound);
            require(GLuint(bound) == fbo && viewport[0] == 1 && viewport[3] == 4);
            window.saveFrame("gl-viewport.png");
            auto* image = cairo_image_surface_create_from_png("gl-viewport.png");
            require(cairo_surface_status(image) == CAIRO_STATUS_SUCCESS);
            auto* pixels = reinterpret_cast<Uint32*>(cairo_image_surface_get_data(image));
            int count = 0;
            for (int i = 0;
                 i < cairo_image_surface_get_width(image) * cairo_image_surface_get_height(image);
                 ++i)
                if (pixels[i] == (frame == 0 ? 0xffff0000u : 0xff00ff00u))
                    ++count;
            cairo_surface_destroy(image);
            require(count > 100 && glGetError() == GL_NO_ERROR);
            if (++frame == 2)
                window.close();
            else
                window.requestRedraw();
        };
        app.run();
        require(frame == 2);
        glDeleteFramebuffers(1, &fbo);
    }
    SDL_GL_DestroyContext(context);
}
