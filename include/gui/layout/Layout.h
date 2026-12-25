#pragma once
#include <gui/Context.h>
#include <functional>
#include <vector>

namespace gui {
struct Size {
    enum class Mode { Fill, Fit, Fixed };
    Mode mode;
    float value{};
    static constexpr Size Fill() { return {Mode::Fill}; }
    static constexpr Size Weighted(float weight) { return {Mode::Fill, weight}; }
    static constexpr Size Fit() { return {Mode::Fit}; }
    static constexpr Size Fixed(float value) { return {Mode::Fixed, value}; }
};

enum class Align { Start, Center, End };
struct Style {
    Size width = Size::Fill();
    Size height = Size::Fill();
    float padding{};
    float gap{};
    Color background{0, 0, 0, 0};
    // Upper bound on the resolved width, for Fit and Fill widths. Zero is no cap.
    float maxWidth{};
    // Cross-axis placement of children that are smaller than the container.
    Align align = Align::Start;
};

struct Layout {
    enum class Axis { Horizontal, Vertical };
    Axis axis;
    Style style;
    std::vector<Layout> children;
    Vec2 intrinsic{};
    std::function<void(Canvas)> paint{};
    // Reports each child's index and arranged bounds inside the padded area.
    std::function<void(size_t, Rect)> placed{};
    // Leaf content whose height depends on its width, such as wrapped text.
    // Receives the content width in units, or a negative width to measure
    // unconstrained. Returns the content size. Content is used otherwise.
    std::function<Vec2(float)> reflow{};
    // Leaf natural content size, without padding. Kept so measuring is idempotent.
    Vec2 content{};
};

Layout Row(Style style, std::vector<Layout> children);
Layout Column(Style style, std::vector<Layout> children);
Layout Box(Style style, Vec2 intrinsic = {}, std::function<void(Canvas)> paint = {});
} // namespace gui
