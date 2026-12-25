#include <gui/Gui.h>
#include "../src/DecorationOrder.h"
#include <stdexcept>

using namespace gui;
void require(bool ok) {
    if (!ok)
        throw std::runtime_error("Layout assertion failed");
}

int main() {
    Context ctx;
    ctx.beginFrame({400, 240}, 2, 40);
    auto tree = Column(
        {.padding = 5, .gap = 4},
        {Row({.height = Size::Fit(), .padding = 2, .gap = 3},
             {Box({.width = Size::Fixed(20), .height = Size::Fixed(10), .background = {1}}),
              Box({.height = Size::Fit(), .background = {2}}, {15, 16}), Box({.background = {3}})}),
         Box({.background = {4}})});
    ctx.automatic().layout(tree);
    auto commands = ctx.drawList().commands();
    require(commands.size() == 4);
    auto first = commands[0].pixels;
    require(first.x == 14 && first.y == 54 && first.width == 40 && first.height == 20);
    require(commands[1].pixels.width == 160 && commands[2].pixels.width == 160);
    require(commands[2].pixels.height == 32);
    require(commands[3].pixels.y == 98 && commands[3].pixels.height == 132);
    ctx.manual(1, {8, 12}).layout(tree);
    commands = ctx.drawList().commands();
    require(commands.size() == 8 && commands[4].pixels.x == 15 && commands[4].pixels.y == 59);
    require(commands[5].pixels.width == 180);
    bool painted = false;
    ctx.manual().layout(Box({.padding = 10}, {}, [&](Canvas box) {
        require(box.size.x == 380 && box.size.y == 180 && box.origin.y == 50);
        painted = true;
    }));
    require(painted);
    require(detail::buttons("X_IAM", true) == "X_IAM");
    require(detail::buttons("close,minimize,maximize", false) == "XIA");
}
