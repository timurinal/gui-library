#include <gui/Gui.h>
#include <SDL3/SDL_main.h>
#include <stdexcept>

int main(int, char**) {
    gui::Application app;
    gui::Window window("Hyprland", 640, 480);
    gui::Context context;
    window.enable(gui::WindowFlags::ClientSideDecorations);
    window.beginFrame(context);
    if (context.manual().origin.y != 0 ||
        !(SDL_GetWindowFlags(window.nativeHandle()) & SDL_WINDOW_BORDERLESS))
        throw std::runtime_error("Hyprland should have no title bar");
    SDL_Event click{};
    click.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.windowID = SDL_GetWindowID(window.nativeHandle());
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = 45;
    click.button.y = 15;
    window.processEvent(context, click);
    window.endFrame(context);
    if (!context.drawList().commands().empty() || !context.automatic().input.pressed)
        throw std::runtime_error("Unexpected decoration or swallowed content click");
}
