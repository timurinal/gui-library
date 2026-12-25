#pragma once
#include <gui/gui.hpp>
namespace gui::detail {
struct DockInput {
    Vec2 point;
    std::string dragged;
    bool released;
};
DockInput dockInput();
void dockHandle(const std::string& id);
void region(std::function<void(Rect)> fn);
void preview(Rect r);
} // namespace gui::detail
