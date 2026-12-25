#include "../src/rendering/Effects.h"
#include <SDL3/SDL_main.h>
#include <stdexcept>

int main(int, char**) {
    gui::Application app;
    gui::Window window("GPU effects", 120, 80);
    gui::SDLGpuRenderer gpu(window);
    gui::Effects effects;
    auto* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 120, 80);
    auto* cr = cairo_create(surface);
    effects.attach(cr);
    auto present = [&] {
        cairo_surface_flush(surface);
        gpu.compositor().present(window.nativeHandle(), effects, surface);
        gpu.compositor().capture(surface);
        effects.commands.clear();
    };
    auto pixel = [&](int x, int y) {
        cairo_surface_flush(surface);
        return reinterpret_cast<Uint32*>(cairo_image_surface_get_data(surface))[120 * y + x];
    };
    gui::Look look;
    look.apply("background:linear-gradient(#000000,#ffffff);border-radius:9px;box-shadow:0 4px 6px "
               "#000000a0");
    look.panel(cr, {10, 10, 100, 50});
    present();
    if ((pixel(60, 63) >> 24) == 0 || (pixel(10, 10) >> 24) == 255 ||
        (pixel(20, 20) & 255) >= (pixel(90, 40) & 255))
        throw std::runtime_error("Shadow, gradient or radius missing");
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    gui::Look black;
    black.apply("background:#000");
    black.panel(cr, {0, 0, 120, 80});
    gui::Look white;
    white.apply("background:#fff");
    white.panel(cr, {60, 0, 60, 80});
    gui::Look glass;
    glass.apply("backdrop-filter:blur(6px);background:#ffffff22");
    glass.panel(cr, {20, 20, 80, 40});
    present();
    auto left = pixel(59, 40) & 255, right = pixel(60, 40) & 255;
    if (left <= 34 || right >= 255 || left >= right || pixel(59, 5) != 0xff000000)
        throw std::runtime_error("Blur failed or leaked outside panel");
    black.panel(cr, {0, 0, 120, 80});
    cairo_paint(cr);
    glass.panel(cr, {20, 20, 80, 40});
    present();
    if ((pixel(60, 40) & 255) > 35)
        throw std::runtime_error("Stale backdrop after repaint");

    // Layered shadows keep their own offsets and colours.
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    gui::Look blackBg;
    blackBg.apply("background:#000000");
    blackBg.panel(cr, {0, 0, 120, 80});
    gui::Look card;
    card.apply("background:#ffffff;border-radius:8;box-shadow:0 3 2 #ff0000, 0 18 10 #0000ff");
    card.panel(cr, {30, 10, 60, 40});
    present();
    auto nearShadow = pixel(60, 52), farShadow = pixel(60, 72), body = pixel(60, 30);
    // Near the card the red layer dominates; further down the offset blue layer shows.
    if (body != 0xffffffff || int(nearShadow >> 16 & 255) < 120 ||
        (nearShadow >> 16 & 255) <= (nearShadow & 255) || (farShadow & 255) < 30 ||
        (farShadow & 255) <= (farShadow >> 16 & 255))
        throw std::runtime_error("Layered shadows missing or misplaced");

    // Liquid glass refracts the backdrop and adds a bright rim highlight.
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    blackBg.panel(cr, {0, 0, 120, 80});
    gui::Look redBlock;
    redBlock.apply("background:#ff0000");
    redBlock.panel(cr, {0, 0, 60, 80});
    gui::Look blueBlock;
    blueBlock.apply("background:#0000ff");
    blueBlock.panel(cr, {60, 0, 60, 80});
    gui::Look liquid;
    liquid.apply("background:#ffffff00;border-radius:14;backdrop-filter:blur(8px) saturate(1.4);"
                 "glass:liquid;border:1px solid #ffffff40");
    liquid.panel(cr, {15, 15, 90, 50});
    present();
    auto lum = [](Uint32 v) {
        return int((v >> 16) & 255) + int((v >> 8) & 255) + int(v & 255);
    };
    auto center = pixel(60, 40);
    int best = 0;
    for (int y = 16; y < 26; ++y)
        for (int x = 30; x < 90; ++x)
            best = std::max(best, lum(pixel(x, y)));
    if ((center & 255) < 40 || ((center >> 16) & 255) < 40 || best < lum(center) + 30)
        throw std::runtime_error("Liquid glass refraction or rim highlight missing");
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
}
