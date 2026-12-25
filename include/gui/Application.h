#pragma once
#include <gui/Context.h>
#include <gui/Window.h>
#include <functional>

namespace gui {
class Application {
  public:
    Application();
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    // Owns the event loop and renderer for a single window.
    void run(Window& window, const std::function<void(Context&)>& draw,
             Color background = {22, 25, 35});
};
} // namespace gui
