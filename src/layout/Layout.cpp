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
    Layout box{Layout::Axis::Horizontal, style, {}, intrinsic, std::move(paint)};
    box.content = intrinsic;
    return box;
}

namespace {
float gaps(const Layout& node) {
    return node.children.empty() ? 0 : (node.children.size() - 1) * node.style.gap;
}
float weight(const Layout& child, bool row) {
    auto value = (row ? child.style.width : child.style.height).value;
    return value > 0 ? value : 1.f;
}

// Measures node for an available width (negative means unconstrained).
// Fill children contribute their natural size to a Fit parent. The actual
// share is resolved only once the parent has an assigned extent. A leaf with
// a reflow hook, such as wrapped text, reports its height for the width it is
// given, so containers get the height the wrapped content really needs.
void measure(Layout& node, float available) {
    const auto& s = node.style;
    for (float v :
         {s.width.value, s.height.value, s.padding, s.gap, s.maxWidth, node.intrinsic.x, node.intrinsic.y})
        if (!std::isfinite(v) || v < 0)
            throw std::invalid_argument("Invalid layout dimension");
    const bool row = node.axis == Layout::Axis::Horizontal;
    const float padding = s.padding;
    auto full = [&](Size size, float content) {
        return size.mode == Size::Mode::Fixed ? size.value : content + 2 * padding;
    };
    auto capped = [&](float value) {
        return s.maxWidth > 0 ? std::min(value, s.maxWidth) : value;
    };
    if (node.children.empty()) {
        Vec2 natural = node.reflow ? node.reflow(-1) : node.content;
        float naturalWidth = capped(full(s.width, natural.x));
        float width = s.width.mode == Size::Mode::Fixed
                          ? s.width.value
                      : s.width.mode == Size::Mode::Fill && available >= 0 ? capped(available)
                                                                           : naturalWidth;
        float contentHeight = node.reflow ? node.reflow(std::max(0.f, width - 2 * padding)).y
                                          : natural.y;
        node.intrinsic = {width, full(s.height, contentHeight)};
        return;
    }
    // The natural pass is only needed when the width is not yet known, or (for
    // rows) to find the natural widths of Fit children that take part in the
    // remaining-space split.
    const bool knownWidth =
        s.width.mode == Size::Mode::Fixed || (s.width.mode == Size::Mode::Fill && available >= 0);
    const bool needNatural = !knownWidth;
    float naturalWidth = 0;
    if (needNatural) {
        float sum = gaps(node), cross = 0;
        for (auto& child : node.children) {
            measure(child, -1);
            sum += row ? child.intrinsic.x : child.intrinsic.y;
            cross = std::max(cross, row ? child.intrinsic.y : child.intrinsic.x);
        }
        naturalWidth = capped((row ? sum : cross) + 2 * padding);
    }
    float width = s.width.mode == Size::Mode::Fixed
                      ? s.width.value
                  : s.width.mode == Size::Mode::Fill && available >= 0 ? capped(available)
                                                                       : naturalWidth;
    float contentWidth = std::max(0.f, width - 2 * padding);
    float contentHeight = 0;
    if (row) {
        if (!needNatural) {
            // Only Fit children need their natural width to compute the split.
            for (auto& child : node.children)
                if (child.style.width.mode == Size::Mode::Fit)
                    measure(child, -1);
        }
        float remaining = contentWidth - gaps(node), fills = 0;
        for (auto& child : node.children) {
            const auto& w = child.style.width;
            if (w.mode == Size::Mode::Fill)
                fills += weight(child, row);
            else if (w.mode == Size::Mode::Fixed)
                remaining -= w.value;
            else
                remaining -= child.intrinsic.x;
        }
        const float share = fills ? std::max(0.f, remaining) / fills : 0;
        auto measured = [&](const Layout& child) {
            const auto& w = child.style.width;
            return needNatural || w.mode != Size::Mode::Fixed;
        };
        for (auto& child : node.children) {
            const auto& w = child.style.width;
            if (w.mode == Size::Mode::Fill)
                measure(child, share * weight(child, row));
            else if (w.mode == Size::Mode::Fixed && !needNatural)
                measure(child, w.value);
            (void)measured;
            contentHeight = std::max(contentHeight, child.intrinsic.y);
        }
    } else {
        for (auto& child : node.children) {
            const auto& w = child.style.width;
            if (w.mode == Size::Mode::Fixed) {
                if (!needNatural)
                    measure(child, w.value);
            } else if (w.mode == Size::Mode::Fill) {
                measure(child, contentWidth);
            } else if (!needNatural) {
                measure(child, -1);
            }
            contentHeight += child.intrinsic.y;
        }
        contentHeight += gaps(node);
    }
    node.intrinsic = {width, full(s.height, contentHeight)};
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
    const float crossSize = row ? inner.size.y : inner.size.x;
    for (size_t i = 0; i < node.children.size(); ++i) {
        const auto& child = node.children[i];
        const float w = resolve(child.style.width, child.intrinsic.x,
                                row ? share * weight(child) : inner.size.x);
        const float h = resolve(child.style.height, child.intrinsic.y,
                                row ? inner.size.y : share * weight(child));
        const float childCross = row ? h : w;
        float cross = 0;
        if (s.align == Align::Center)
            cross = (crossSize - childCross) / 2;
        else if (s.align == Align::End)
            cross = crossSize - childCross;
        Rect bounds{row ? offset : cross, row ? cross : offset, w, h};
        arrange(child, subview(inner, bounds));
        if (node.placed)
            node.placed(i, bounds);
        offset += (row ? w : h) + s.gap;
    }
}
} // namespace

// Qualified: inside these members an unqualified measure() would find itself.
Vec2 Canvas::measure(Layout& root, float width) const {
    gui::measure(root, width);
    return root.intrinsic;
}
Vec2 Canvas::layout(Layout root) const {
    gui::measure(root, size.x);
    auto canvas = *this;
    canvas.size = {resolve(root.style.width, root.intrinsic.x, size.x),
                   resolve(root.style.height, root.intrinsic.y, size.y)};
    arrange(root, canvas);
    return root.intrinsic;
}
} // namespace gui
