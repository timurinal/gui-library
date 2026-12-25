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
    // A reflow leaf reports its height for the width layout hands it.
    Layout wrapped = Box({.width = Size::Fill(), .height = Size::Fit()}, {});
    wrapped.reflow = [](float width) {
        return width < 0 ? Vec2{20, 10} : Vec2{width, width < 50 ? 80.f : 40.f};
    };
    Layout reflowing = Column({.width = Size::Fill(), .height = Size::Fit(), .padding = 5},
                              {std::move(wrapped)});
    ctx.beginFrame({600, 400}, 1);
    auto wide = ctx.automatic().measure(reflowing, 110);
    require(wide.x == 110 && wide.y == 50);
    auto narrow = ctx.automatic().measure(reflowing, 40);
    require(narrow.x == 40 && narrow.y == 90);
    // Unconstrained, the natural width applies and the leaf reflows to it.
    auto natural = ctx.automatic().measure(reflowing);
    require(natural.x == 30 && natural.y == 90);
    // maxWidth caps a Fill width and the wrapping leaf reflows to the capped width.
    Layout cappedLeaf = Box({.width = Size::Fill(), .height = Size::Fit(), .maxWidth = 60}, {});
    cappedLeaf.reflow = [](float width) { return width < 0 ? Vec2{200, 10} : Vec2{width, 30}; };
    Layout cappedTree = Column({.width = Size::Fill(), .height = Size::Fit()}, {std::move(cappedLeaf)});
    auto cap = ctx.automatic().measure(cappedTree, 300);
    require(cap.x == 300 && cap.y == 30);
    require(cappedTree.children[0].intrinsic.x == 60);
    // A Fit leaf caps its natural width too, so short content still fits under the cap.
    Layout fitLeaf = Box({.width = Size::Fit(), .height = Size::Fit(), .maxWidth = 60}, {});
    fitLeaf.reflow = [](float width) { return width < 0 ? Vec2{200, 10} : Vec2{width, 30}; };
    auto fitCap = ctx.automatic().measure(fitLeaf);
    require(fitCap.x == 60 && fitCap.y == 30);
    // Measuring twice must not accumulate padding on leaf boxes.
    auto padded = [] {
        return Column({.width = Size::Fit(), .height = Size::Fit()},
                      {Box({.width = Size::Fit(), .height = Size::Fixed(34), .padding = 6},
                           {99, 18})});
    };
    Layout paddedTree = padded();
    auto once = ctx.automatic().measure(paddedTree, -1);
    auto twice = ctx.automatic().measure(paddedTree, -1);
    require(once.x == 111 && once.y == 34 && twice.x == 111 && twice.y == 34);
    // Cross-axis alignment centres or ends smaller children.
    ctx.beginFrame({200, 100}, 1);
    Layout aligned = Row(Style{.width = Size::Fixed(100), .height = Size::Fixed(40),
                               .align = Align::Center},
                         {Box({.width = Size::Fixed(20), .height = Size::Fixed(10), .background = {7}}),
                          Box({.width = Size::Fixed(20), .height = Size::Fixed(30), .background = {8}})});
    ctx.automatic().layout(std::move(aligned));
    auto boxes = ctx.drawList().commands();
    require(boxes.size() == 2 && boxes[0].pixels.y == 15 && boxes[1].pixels.y == 5);
}
