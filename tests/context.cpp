#include <gui/Context.h>
#include <stdexcept>

int main() {
    gui::Context ctx;
    ctx.beginFrame({800, 600}, 2);
    SDL_Event click{};
    click.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = 50;
    click.button.y = 30;
    ctx.processEvent(click, {400, 300});

    auto ui = ctx.automatic();
    auto pixels = ctx.manual();
    auto zoom = ctx.manual(4, {20, 12});
    if (ui.size.x != 400 || pixels.size.y != 600 || !ui.input.pressed || ui.input.mouse.x != 50 ||
        pixels.input.mouse.y != 60 || zoom.input.mouse.x != 20 || zoom.input.mouse.y != 12)
        throw std::runtime_error("Input and canvas scales disagree");

    ui.fillRect({1, 2, 3, 4}, {255, 0, 0});
    pixels.fillRect({2, 1, 4, 3}, {0, 255, 0});
    zoom.fillRect({1, 2, 3, 4}, {0, 0, 255});
    auto draws = ctx.drawList().commands();
    if (draws.size() != 3 || draws[0].pixels.height != 8 || draws[1].pixels.y != 1 ||
        draws[2].pixels.x != 24)
        throw std::runtime_error("Mixed drawing coordinates incorrect");

    ctx.beginFrame({1001, 751}, 1.25f);
    auto fractional = ctx.automatic();
    fractional.fillRect({4, 8, 80, 16}, {255, 0, 0});
    auto rect = ctx.drawList().commands().front().pixels;
    if (rect.x != 5 || rect.y != 10 || rect.width != 100 || rect.height != 20 ||
        fractional.input.mouse.x != fractional.size.x / 8)
        throw std::runtime_error("Fractional scale or pointer rounding");
    ctx.beginFrame({800, 600}, 1);
    if (!ctx.drawList().commands().empty() || ctx.automatic().input.pressed ||
        !ctx.automatic().input.down || ctx.automatic().size.x != 800)
        throw std::runtime_error("Frame state incorrect");
}
