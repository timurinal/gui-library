#include <gui/layout/Layout.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace gui {
Layout Row(Style style, std::vector<Layout> children) {
    return {Layout::Axis::Horizontal, style, std::move(children)};
}
Layout Column(Style style, std::vector<Layout> children) {
    return {Layout::Axis::Vertical, style, std::move(children)};
}
Layout Box(Style style, Vec2 intrinsic, std::function<void(Canvas)> paint) {
    return {Layout::Axis::Horizontal, style, {}, intrinsic, std::move(paint)};
}

namespace {
float gaps(const Layout& node) {
    return node.children.empty() ? 0 : (node.children.size() - 1) * node.style.gap;
}

// Fill contributes its natural size to a Fit parent. Resolve the actual
// share only once the parent has an assigned extent.
void measure(Layout& node) {
    const auto& s = node.style;
    for (float v :
         {s.width.value, s.height.value, s.padding, s.gap, node.intrinsic.x, node.intrinsic.y})
        if (!std::isfinite(v) || v < 0)
            throw std::invalid_argument("Invalid layout dimension");
    const bool row = node.axis == Layout::Axis::Horizontal;
    float main = gaps(node), cross = 0;
    for (auto& child : node.children) {
        measure(child);
        main += row ? child.intrinsic.x : child.intrinsic.y;
        cross = std::max(cross, row ? child.intrinsic.y : child.intrinsic.x);
    }
    if (!node.children.empty())
        node.intrinsic = row ? Vec2{main, cross} : Vec2{cross, main};
    auto natural = [&](Size size, float content) {
        return size.mode == Size::Mode::Fixed ? size.value : content + 2 * s.padding;
    };
    node.intrinsic = {natural(s.width, node.intrinsic.x), natural(s.height, node.intrinsic.y)};
}

Canvas subview(Canvas canvas, Rect bounds) {
    canvas.size = {bounds.width, bounds.height};
    canvas.origin.x += bounds.x * canvas.scale;
    canvas.origin.y += bounds.y * canvas.scale;
    canvas.input.mouse.x -= bounds.x;
    canvas.input.mouse.y -= bounds.y;
    return canvas;
}

float resolve(Size size, float natural, float available) {
    return size.mode == Size::Mode::Fill ? available : natural;
}

void arrange(const Layout& node, Canvas canvas) {
    const auto& s = node.style;
    if (s.background.a)
        canvas.fillRect({0, 0, canvas.size.x, canvas.size.y}, s.background);
    const float p = s.padding;
    auto inner = subview(
        canvas, {p, p, std::max(0.f, canvas.size.x - 2 * p), std::max(0.f, canvas.size.y - 2 * p)});
    if (node.paint)
        node.paint(inner);
    const bool row = node.axis == Layout::Axis::Horizontal;
    float remaining = (row ? inner.size.x : inner.size.y) - gaps(node);
    float fills = 0;
    auto weight = [&](const Layout& child) {
        auto value = (row ? child.style.width : child.style.height).value;
        return value > 0 ? value : 1.f;
    };
    for (const auto& child : node.children) {
        if ((row ? child.style.width : child.style.height).mode == Size::Mode::Fill)
            fills += weight(child);
        else
            remaining -= row ? child.intrinsic.x : child.intrinsic.y;
    }
    const float share = fills ? std::max(0.f, remaining) / fills : 0;
    float offset = 0;
    for (size_t i = 0; i < node.children.size(); ++i) {
        const auto& child = node.children[i];
        const float w = resolve(child.style.width, child.intrinsic.x,
                                row ? share * weight(child) : inner.size.x);
        const float h = resolve(child.style.height, child.intrinsic.y,
                                row ? inner.size.y : share * weight(child));
        Rect bounds{row ? offset : 0, row ? 0 : offset, w, h};
        arrange(child, subview(inner, bounds));
        if (node.placed)
            node.placed(i, bounds);
        offset += (row ? w : h) + s.gap;
    }
}
} // namespace

// Qualified: inside these members an unqualified measure() would find itself.
Vec2 Canvas::measure(Layout& root) const {
    gui::measure(root);
    return root.intrinsic;
}
Vec2 Canvas::layout(Layout root) const {
    gui::measure(root);
    auto canvas = *this;
    canvas.size = {resolve(root.style.width, root.intrinsic.x, size.x),
                   resolve(root.style.height, root.intrinsic.y, size.y)};
    arrange(root, canvas);
    return root.intrinsic;
}
} // namespace gui
