#include "Decorations.h"
#include <gui/Window.h>

#include <SDL3/SDL_error.h>
#include <stdexcept>

namespace gui {

Window::Window(const char* title, int width, int height, SDL_WindowFlags flags)
    : Window(title, width, height, flags, nullptr) {}
Window::Window(const char* title, int width, int height, SDL_WindowFlags flags,
               SDL_Window* parent) {
    if (parent) {
        auto properties = SDL_CreateProperties();
        if (!properties)
            throw std::runtime_error(SDL_GetError());
        SDL_SetStringProperty(properties, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title);
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, width);
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, height);
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
                              flags | SDL_WINDOW_UTILITY);
        SDL_SetPointerProperty(properties, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, parent);
        window_ = SDL_CreateWindowWithProperties(properties);
        SDL_DestroyProperties(properties);
    } else
        window_ = SDL_CreateWindow(title, width, height, flags);
    if (!window_) {
        throw std::runtime_error(SDL_GetError());
    }
}

Window::~Window() {
    decorations_.reset();
    SDL_DestroyWindow(window_);
}

void Window::enable(WindowFlags flag) {
    if (flag == WindowFlags::ServerSideDecorations) {
        decorations_.reset();
        if (!SDL_SetWindowBordered(window_, true))
            throw std::runtime_error(SDL_GetError());
        return;
    }
#ifdef GUI_CLIENT_DECORATIONS
    if (!decorations_)
        decorations_ = createDecorations(window_);
#else
    throw std::runtime_error("Client decorations unavailable on this platform");
#endif
}

void Window::beginFrame(Context& context) {
    int w, h;
    if (!SDL_GetWindowSizeInPixels(window_, &w, &h))
        throw std::runtime_error(SDL_GetError());
    const auto scale = SDL_GetWindowDisplayScale(window_);
    context.beginFrame({float(w), float(h)}, scale,
                       decorations_ ? decorations_->prepare(scale) : 0);
}

bool Window::processEvent(Context& context, const SDL_Event& event) {
    if (event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                                         event.window.windowID == SDL_GetWindowID(window_)))
        return false;
    if (SDL_GetWindowFromEvent(&event) != window_ || (decorations_ && decorations_->handle(event)))
        return true;
    int w, h;
    if (!SDL_GetWindowSize(window_, &w, &h))
        throw std::runtime_error(SDL_GetError());
    context.processEvent(event, {float(w), float(h)});
    return true;
}

void Window::endFrame(Context& context) {
    if (decorations_)
        decorations_->draw(context.manual());
}
} // namespace gui
