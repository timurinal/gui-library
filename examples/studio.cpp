#include "Scene.h"
#include <SDL3/SDL_main.h>
#include <iostream>
#include <algorithm>
#include <numeric>
using namespace gui;

int main(int argc, char** argv) {
    auto option = [&](std::string_view name) {
        return std::find(argv + 1, argv + argc, name) != argv + argc;
    };
    bool benchmark = option("--benchmark"), capture = option("--capture"), bgfx = option("--bgfx");
#ifndef WITH_BGFX
    if (bgfx) {
        std::cerr << "Studio needs BGFX API 178+ with the OpenGL backend\n";
        return 2;
    }
#endif
    App app;
#ifdef WITH_OPENGL
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
    app.setTheme(Theme::Dark);
    WindowOptions options{.width = 1180, .height = 740, .minWidth = 720, .minHeight = 480};
#ifdef WITH_OPENGL
    // Destroy GL resources before the application's context, and the context
    // before App destroys its native windows.
    std::optional<Scene> engine;
    OpenGLSurface surface;
    bool copy = option("--gl-readback");
    if (!option("--readback"))
        options.openGL = &surface;
    auto window = app.createWindow("Studio", options);
    engine.emplace(options.openGL ? window.nativeHandle() : nullptr, bgfx, copy);
    auto& scene = *engine;
#else
    auto window = app.createWindow("Studio", options);
    Scene scene;
#endif
    std::string pathLabel = "SDL GPU";
    Uint32 width = 0, height = 0;
    int frames = 0;
    DockSpace workspace(app, window);
    float angle = .62f;
    bool play = false;
    std::string status = "Drag tabs to split or detach";
    workspace.add("scene", "Scene", [&] {
        Viewport("engine",
                 [&](const Framebuffer& target) {
                     width = target.width;
                     height = target.height;
#ifdef WITH_OPENGL
                     pathLabel = std::string(bgfx ? "GL + BGFX" : "OpenGL") +
                                 (!target.glTexture ? "  /  SDL readback"
                                  : copy            ? "  /  GL readback"
                                                    : "  /  Zero-copy");
#endif
                     scene.render(target, angle + (benchmark ? frames * .01f
                                                   : play ? float(SDL_GetTicks() % 60000) * .0006f
                                                          : 0));
                 },
                 {.flipY = true, .continuous = play});
    });
    workspace.add("objects", "Hierarchy", [] {
        Column({.width = Fill(), .gap = 6}, [] {
            Text("  WORLD", {.className = "muted"});
            Text("    Camera");
            Text("    Directional light");
            Text("    Cube", {.width = Fill(), .padding = 9, .className = "selected"});
        });
    });
    workspace.add("properties", "Inspector", [&] {
        Column({.width = Fill(), .gap = 12}, [&] {
            Heading("Cube");
            Text("Rotation Y", {.className = "muted"});
            Row({.width = Fill(), .gap = 4}, [&] {
                if (Button("−"))
                    angle -= .15f;
                Text(std::format("{:.2f}", angle),
                     {.width = Fill(), .height = Fixed(38), .css = "text-align:center"});
                if (Button("+"))
                    angle += .15f;
            });
            if (Button("Reset", {.width = Fill()}))
                angle = .62f;
        });
    });
    workspace.add("log", "Console", [&] {
        Text(pathLabel);
        Text(status, {.className = "muted"});
    });
    auto preset = [&](bool focus) {
        workspace.dock("scene");
        workspace.dock("properties", "scene");
        workspace.dock("objects", "scene");
        workspace.dock("log", "scene");
        if (!focus) {
            workspace.dock("objects", "scene", DockSide::Left, .19f);
            workspace.dock("properties", "scene", DockSide::Right, .26f);
            workspace.dock("log", "scene", DockSide::Bottom, .22f);
        } else
            workspace.dock("scene", "log");
    };
    preset(false);
    auto* pref = SDL_GetPrefPath("gui-library", "studio");
    if (!pref)
        throw std::runtime_error(SDL_GetError());
    auto directory = std::filesystem::path(pref);
    SDL_free(pref);
    int slot = 1;
    window.update += [&] {
        Row({.width = Fill(), .padding = 8, .gap = 6, .className = "chrome"}, [&] {
            Heading("Studio", {.height = Fixed(38), .css = "font-size:18px"});
            if (Button(play ? "Pause" : "Play", {.className = "primary"}))
                play = !play;
            Spacer();
            if (Button("Edit"))
                preset(false);
            if (Button("Focus"))
                preset(true);
            if (Button(std::format("Slot {}", slot)))
                slot = slot % 3 + 1;
            auto path = directory / std::format("layout-{}.dock", slot);
            try {
                if (Button("Save")) {
                    workspace.save(path);
                    status = "Layout saved";
                }
                if (Button("Load")) {
                    workspace.load(path);
                    status = "Layout loaded";
                }
            } catch (const std::exception& ex) {
                status = ex.what();
                std::cerr << status << '\n';
            }
        });
        workspace.show();
    };
    std::vector<double> timings;
    Uint64 previous = 0;
    window.afterDraw += [&] {
        ++frames;
        if (capture && frames == 2)
            window.saveFrame("studio.png");
#ifdef WITH_OPENGL
        scene.present();
#endif
        if (capture) {
            if (frames == 2)
                window.close();
            else
                window.requestRedraw();
        } else if (benchmark) {
            auto now = SDL_GetTicksNS();
            if (frames > 11)
                timings.push_back((now - previous) / 1e6);
            previous = now;
            if (timings.size() == 100) {
                std::sort(timings.begin(), timings.end());
                SDL_Log("%s %ux%u 100 frames mean %.2f median %.2f p95 %.2f ms", pathLabel.c_str(),
                        width, height, std::accumulate(timings.begin(), timings.end(), 0.) / 100,
                        timings[49], timings[94]);
                window.close();
            } else
                window.requestRedraw();
        }
    };
    return app.run();
}
