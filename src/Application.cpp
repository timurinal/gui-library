#include <gui/Application.h>
#include <gui/rendering/SDLGpuRenderer.h>
#include <SDL3/SDL_init.h>
#include <stdexcept>

namespace gui {
Application::Application() {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
}

Application::~Application() { SDL_QuitSubSystem(SDL_INIT_VIDEO); }

void Application::run(Window& window, const std::function<void(Context&)>& draw, Color background) {
    SDLGpuRenderer renderer(window);
    Context context;
    auto* handle = window.nativeHandle();
    for (;;) {
        SDL_PumpEvents();
        window.beginFrame(context);
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (!window.processEvent(context, event))
                return;
        }
        if (SDL_GetWindowFlags(handle) & SDL_WINDOW_MINIMIZED) {
            SDL_WaitEventTimeout(nullptr, 100);
            continue;
        }
        draw(context);
        window.endFrame(context);
        renderer.render(context.drawList(), background);
    }
}
} // namespace gui
