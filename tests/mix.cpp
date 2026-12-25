#include "../src/Appearance.h"
#include <stdexcept>

using namespace gui;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main() {
    Look from;
    from.apply("background:#ffffff;box-shadow:0 1px 2px #17203a0d, 0 3px 8px #17203a10");
    Look to;
    to.apply("background:transparent");
    require(from.shadows.size() == 2 && to.shadows.empty(), "setup");
    // Fading shadows out must fade their alpha, not move toward opaque black.
    for (float t : {0.25f, 0.5f, 0.75f, 1.f}) {
        Look mixed = mixLookProp(from, to, MaskShadow, t);
        require(mixed.shadows.size() == 2, "layer count");
        for (const auto& s : mixed.shadows) {
            unsigned expect = unsigned(13 * (1.f - t) + 0.5f);
            unsigned a = s.color.a;
            if (t == 1.f)
                require(a == 0, "shadow should be fully transparent at the end");
            else
                require(a <= 16 && a + 1 >= expect, "shadow alpha must fade out");
        }
    }
    // Shadows fading in start transparent.
    Look half = mixLookProp(to, from, MaskShadow, 0.5f);
    require(half.shadows.size() == 2, "fade in layer count");
    for (const auto& s : half.shadows)
        require(s.color.a <= 10, "faded-in shadow must start transparent");
    return 0;
}
