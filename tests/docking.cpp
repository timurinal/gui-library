#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <fstream>
#include <stdexcept>
#include <cairo.h>

using namespace gui;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main(int, char**) {
    App app;
    auto w = app.createWindow("Dock host");
    auto* device = w.gpuDevice();
    SDL_GPUTextureCreateInfo spec{};
    spec.type = SDL_GPU_TEXTURETYPE_2D;
    spec.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    spec.width = spec.height = 4;
    spec.layer_count_or_depth = spec.num_levels = 1;
    spec.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    auto* native = SDL_CreateGPUTexture(device, &spec);
    require(native, "Texture allocation failed");
    auto* cmd = SDL_AcquireGPUCommandBuffer(device);
    SDL_GPUColorTargetInfo info{};
    info.texture = native;
    info.load_op = SDL_GPU_LOADOP_CLEAR;
    info.store_op = SDL_GPU_STOREOP_STORE;
    info.clear_color = {0, 1, 0, 1};
    SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &info, 1, nullptr));
    require(SDL_SubmitGPUCommandBuffer(cmd), "Engine draw failed");
    DockSpace space(app, w);
    space.add("a", "Preview", [] {
        Viewport("pixels", [](const Framebuffer& f) {
            f.upload([](auto bytes) {
                for (size_t i = 0; i < bytes.size(); i += 4) {
                    bytes[i] = std::byte{0xff};
                    bytes[i + 1] = bytes[i + 2] = std::byte{};
                    bytes[i + 3] = std::byte{0xff};
                }
            });
        });
    });
    space.add("b", "Inspector", [] { Text("Transform"); });
    space.add("c", "Log", [&] { Image(native); });
    space.dock("b", "a", DockSide::Right, .3f);
    space.dock("c", "a", DockSide::Bottom, .3f);
    space.save("edit.layout");
    space.dock("c", "b");
    space.save("review.layout");
    space.load("edit.layout");
    std::ofstream("invalid.layout") << "GUI-Dock 1\nrow 0.4\ngroup 1 a a\n";
    bool caught = false;
    try {
        space.load("invalid.layout");
    } catch (const std::exception&) {
        caught = true;
    }
    require(caught, "Truncated file accepted");
    w.update += [&] { space.show(); };
    int stage = 0;
    auto* host = w.nativeHandle();
    auto drag = [&](const std::string& id, Vec2 dest) {
        auto r = w.bounds("dock." + id).value();
        float k = SDL_GetWindowDisplayScale(host) / SDL_GetWindowPixelDensity(host);
        SDL_Event e{};
        e.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.windowID = SDL_GetWindowID(host);
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = (r.x + r.width / 2) * k;
        e.button.y = (r.y + 10) * k;
        SDL_PushEvent(&e);
        SDL_Event m{};
        m.motion.type = SDL_EVENT_MOUSE_MOTION;
        m.motion.windowID = e.button.windowID;
        m.motion.x = dest.x * k;
        m.motion.y = dest.y * k;
        SDL_PushEvent(&m);
        e.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.x = m.motion.x;
        e.button.y = m.motion.y;
        SDL_PushEvent(&e);
    };
    w.afterDraw += [&] {
        auto a = w.bounds("dock.a").value();
        if (stage == 0) {
            auto r = w.bounds("pixels").value();
            w.saveFrame("viewport.png");
            auto* png = cairo_image_surface_create_from_png("viewport.png");
            float scale = SDL_GetWindowDisplayScale(host);
            int x = (r.x + r.width / 2) * scale, y = (r.y + r.height / 2) * scale;
            auto* row = cairo_image_surface_get_data(png) + y * cairo_image_surface_get_stride(png);
            require(reinterpret_cast<Uint32*>(row)[x] == 0xffff0000,
                    "External texture pixel mismatch");
            auto log = w.bounds("dock.c").value();
            auto* green = cairo_image_surface_get_data(png) +
                          int((log.y + 64) * scale) * cairo_image_surface_get_stride(png);
            require(reinterpret_cast<Uint32*>(green)[x] == 0xff00ff00,
                    "Native texture pixel mismatch");
            cairo_surface_destroy(png);
            require(w.bounds("dock.c")->y > a.y, "Vertical split missing");
            drag("b", {-100, 100});
            ++stage;
        } else if (stage == 1) {
            auto* child = space.detachedWindow("b");
            if (!child)
                return;
            static int ticks = 0;
            if (ticks++ < 2) {
                w.requestRedraw();
                return;
            }
            require(SDL_GetWindowParent(child) == host &&
                        (SDL_GetWindowFlags(child) & SDL_WINDOW_UTILITY),
                    "Not a transient tool");
            space.save("float.layout");
            if (SDL_getenv("DOCK_INSPECT"))
                SDL_Delay(2000);
            space.load("review.layout");
            ++stage;
        } else if (stage == 2) {
            require(!space.detachedWindow("b") && w.bounds("dock.b")->y == w.bounds("dock.c")->y,
                    "Layout switch failed");
            space.load("float.layout");
            ++stage;
        } else if (stage == 3) {
            auto* child = space.detachedWindow("b");
            require(child, "Floating group not restored");
            SDL_Event e{};
            e.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
            e.window.windowID = SDL_GetWindowID(child);
            SDL_PushEvent(&e);
            ++stage;
        } else if (stage == 4 && !space.detachedWindow("b")) {
            require(w.bounds("dock.b").has_value(), "Window close did not dock");
            auto r = w.bounds("dock.c").value();
            drag("b", {r.x + r.width / 2, r.y + 64});
            ++stage;
        } else if (stage == 5 && w.bounds("dock.b")->y > a.y)
            w.close();
    };
    int result = app.run();
    SDL_ReleaseGPUTexture(device, native);
    return result;
}
