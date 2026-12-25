#include <gui/gui.hpp>
#include <SDL3/SDL_main.h>

int main(int argc, char** argv) {
    gui::App app;
    auto window = app.createWindow("Counter");
    int count = 0;
    window.update += [&] {
        gui::Center([&] {
            gui::Column({.padding = 28, .gap = 12, .className = "card"}, [&] {
                gui::Heading("Counter", {.width = gui::Fill(), .css = "text-align:center"});
                gui::Text(std::to_string(count),
                          {.width = gui::Fill(),
                           .css = "font-size:36px;text-align:center;font-weight:600"});
                gui::Row({.gap = 8}, [&] {
                    if (gui::Button("−"))
                        --count;
                    if (gui::Button("Reset"))
                        count = 0;
                    if (gui::Button("+", {.className = "primary"}))
                        ++count;
                });
            });
        });
    };
#ifdef COUNTER_TEST
    extern void exerciseCounter(gui::App&,gui::AppWindow, int&, int, char**);
    exerciseCounter(app,window, count, argc, argv);
#endif
    return app.run();
}
