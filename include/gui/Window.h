#pragma once

#include <SDL3/SDL_video.h>
#include <SDL3/SDL_events.h>
#include <memory>

namespace gui {
enum class WindowFlags { ServerSideDecorations, ClientSideDecorations };
class Decorations;
class Context;

// Create and destroy on the main thread while SDL video is initialized.
class Window {
  public:
    Window(const char* title, int width, int height,
           SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE);
    Window(const char* title, int width, int height, SDL_WindowFlags flags, SDL_Window* parent);
    ~Window();
    void enable(WindowFlags flag);

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Borrowed handle. Release rendering resources before destroying the window.
    [[nodiscard]] SDL_Window* nativeHandle() const noexcept { return window_; }

    // Custom loops use the same frame handling as Application::run.
    void beginFrame(Context& context);
    // Returns false on a quit or close request.
    bool processEvent(Context& context, const SDL_Event& event);
    void endFrame(Context& context);

  private:
    std::unique_ptr<Decorations> decorations_;
    SDL_Window* window_;
};

} // namespace gui
