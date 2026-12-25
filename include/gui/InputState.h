#pragma once
#include <gui/core/Vec2.h>

namespace gui {
struct InputState {
    Vec2 mouse;
    bool down{}, pressed{}, released{};
};
} // namespace gui
