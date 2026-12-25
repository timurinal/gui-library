#include <library.h>
#include <stdexcept>
#include <gui/Gui.h>
#include <SDL3/SDL_main.h>
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    try {
        hello();
        gui::Application app;
        gui::Window window("GUI Library", 960, 600);
        bool smoke = false;
        for (int i = 1; i < argc; ++i) {
            std::string_view arg = argv[i];
            if (arg == "--test-close")
                smoke = true;
            if (arg == "--csd")
                window.enable(gui::WindowFlags::ClientSideDecorations);
            if (arg == "--ssd")
                window.enable(gui::WindowFlags::ServerSideDecorations);
        }
        int frames = 0;
        app.run(window, [&](gui::Context& context) {
            using namespace gui;
            constexpr auto fit = Size::Fit();
            constexpr auto fixed = Size::Fixed;
            constexpr Color panel{36, 40, 54}, blue{94, 125, 251}, mint{54, 200, 164},
                coral{255, 135, 104};
            auto tile = [=](Color color) {
                return Column(
                    {.padding = 16, .gap = 12, .background = {36, 40, 54}},
                    {Box({.background = color}),
                     Box({.width = fit, .height = fixed(6), .background = {122, 133, 159}},
                         {48, 6})});
            };
            context.automatic().layout(Column(
                {.padding = 24, .gap = 16},
                {Row({.height = fit, .padding = 12, .gap = 8, .background = panel},
                     {Box({.width = fixed(48), .height = fixed(12), .background = blue}), Box({}),
                      Box({.width = fixed(12), .height = fixed(12), .background = mint}),
                      Box({.width = fixed(12), .height = fixed(12), .background = coral})}),
                 Row({.gap = 16}, {tile(blue), tile(mint), tile(coral)})}));

            // Physical-pixel footer shares the frame with the scaled layout.
            context.manual().layout(
                Column({}, {Box({}), Row({.height = fixed(3), .gap = 2},
                                         {Box({.background = blue}), Box({.background = mint}),
                                          Box({.background = coral})})}));

            if (smoke && ++frames == 3) {
                SDL_Event close{};
                close.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
                close.window.windowID = SDL_GetWindowID(window.nativeHandle());
                if (!SDL_PushEvent(&close))
                    throw std::runtime_error(SDL_GetError());
            }
        });
        return smoke && frames < 3 ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
