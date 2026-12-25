#include "decorations/Linux.h"
#include <cmath>
#include <stdexcept>
#include <utility>

namespace gui {
// Both Cairo and QImage supply premultiplied ARGB32. Cache equal-color runs.
void TitleBar::raster(const Uint32* pixels, int width, int rows, int stride) {
    image.clear();
    for (int y = 0; y < rows; ++y, pixels += stride) {
        for (int x = 0; x < width;) {
            const int start = x;
            Uint32 c = pixels[x++];
            while (x < width && pixels[x] == c)
                ++x;
            Uint8 a = c >> 24;
            if (!a)
                continue;
            auto channel = [&](int shift) { return Uint8(((c >> shift) & 255) * 255 / a); };
            image.fillRect({float(start), float(y), float(x - start), 1},
                           {channel(16), channel(8), channel(0), a});
        }
    }
}

namespace {
class LinuxFrame final : public Decorations {
    SDL_Window* window_;
    std::unique_ptr<TitleBar> bar_;
    int width_{}, height_{};
    float unit_ = 1;
    char hover_{}, pressed_{};
    bool captured_{};
    bool fullscreen() const { return SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN; }
    char at(float x, float y) const {
        for (auto [action, b] : bar_->buttons)
            if (x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height)
                return action;
        return 0;
    }
    static SDL_HitTestResult SDLCALL hit(SDL_Window* window, const SDL_Point* p, void* data) {
        auto& d = *static_cast<LinuxFrame*>(data);
        auto flags = SDL_GetWindowFlags(window);
        if (flags & SDL_WINDOW_FULLSCREEN)
            return SDL_HITTEST_NORMAL;
        if (d.bar_ && d.at(p->x / d.unit_, p->y / d.unit_))
            return SDL_HITTEST_NORMAL;
        if ((flags & SDL_WINDOW_RESIZABLE) && !(flags & SDL_WINDOW_MAXIMIZED)) {
            float edge = 5 * d.unit_;
            bool l = p->x < edge, r = p->x >= d.width_ - edge, t = p->y < edge,
                 b = p->y >= d.height_ - edge;
            if (t)
                return l   ? SDL_HITTEST_RESIZE_TOPLEFT
                       : r ? SDL_HITTEST_RESIZE_TOPRIGHT
                           : SDL_HITTEST_RESIZE_TOP;
            if (b)
                return l   ? SDL_HITTEST_RESIZE_BOTTOMLEFT
                       : r ? SDL_HITTEST_RESIZE_BOTTOMRIGHT
                           : SDL_HITTEST_RESIZE_BOTTOM;
            if (l)
                return SDL_HITTEST_RESIZE_LEFT;
            if (r)
                return SDL_HITTEST_RESIZE_RIGHT;
        }
        return d.bar_ && p->y < d.bar_->height * d.unit_ ? SDL_HITTEST_DRAGGABLE
                                                         : SDL_HITTEST_NORMAL;
    }
    void activate(char action, float x, float y) {
        auto flags = SDL_GetWindowFlags(window_);
        switch (action) {
        case 'X': {
            SDL_Event close{};
            close.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
            close.window.windowID = SDL_GetWindowID(window_);
            SDL_PushEvent(&close);
            break;
        }
        case 'I':
            SDL_MinimizeWindow(window_);
            break;
        case 'A':
            if (flags & SDL_WINDOW_MAXIMIZED)
                SDL_RestoreWindow(window_);
            else if (flags & SDL_WINDOW_RESIZABLE)
                SDL_MaximizeWindow(window_);
            break;
        case 'M':
            SDL_ShowWindowSystemMenu(window_, int(x), int(y));
            break;
        case 'F':
            SDL_SetWindowAlwaysOnTop(window_, !(flags & SDL_WINDOW_ALWAYS_ON_TOP));
            break;
        }
    }

  public:
    LinuxFrame(SDL_Window* window, std::unique_ptr<TitleBar> bar)
        : window_(window), bar_(std::move(bar)) {
        prepare(SDL_GetWindowDisplayScale(window_));
        if (!SDL_SetWindowHitTest(window_, hit, this))
            throw std::runtime_error(SDL_GetError());
        if (!SDL_SetWindowBordered(window_, false)) {
            std::runtime_error error(SDL_GetError());
            SDL_SetWindowHitTest(window_, nullptr, nullptr);
            throw error;
        }
    }
    ~LinuxFrame() override { SDL_SetWindowHitTest(window_, nullptr, nullptr); }
    float prepare(float scale) override {
        SDL_GetWindowSize(window_, &width_, &height_);
        unit_ = scale / SDL_GetWindowPixelDensity(window_);
        if (!bar_ || fullscreen())
            return 0;
        bar_->update(window_, std::max(1, int(std::round(width_ / unit_))), scale, hover_,
                     pressed_);
        return std::round(bar_->height * scale);
    }
    bool handle(const SDL_Event& e) override {
        if (!bar_)
            return false;
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || fullscreen()) {
            captured_ = false;
            hover_ = pressed_ = 0;
            return false;
        }
        if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE)
            hover_ = 0;
        if (e.type == SDL_EVENT_MOUSE_MOTION)
            hover_ = at(e.motion.x / unit_, e.motion.y / unit_);
        if (e.type != SDL_EVENT_MOUSE_BUTTON_DOWN && e.type != SDL_EVENT_MOUSE_BUTTON_UP)
            return false;
        const auto& b = e.button;
        const bool inside = b.y >= 0 && b.y < bar_->height * unit_;
        if (b.button != SDL_BUTTON_LEFT) {
            if (inside && b.button == SDL_BUTTON_RIGHT && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                activate('M', b.x, b.y);
            return inside;
        }
        hover_ = at(b.x / unit_, b.y / unit_);
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            captured_ = inside;
            pressed_ = hover_;
            if (inside && !hover_ && b.clicks == 2)
                activate('A', b.x, b.y);
            return inside;
        }
        if (!std::exchange(captured_, false))
            return false;
        char action = std::exchange(pressed_, 0);
        if (action && action == hover_)
            activate(action, b.x, b.y);
        return true;
    }
    void draw(Canvas canvas) override {
        if (!bar_ || fullscreen())
            return;
        for (const auto& command : bar_->image.commands())
            canvas.list.fillRect(command.pixels, command.color, command.clip);
    }
};
} // namespace

std::unique_ptr<Decorations> createDecorations(SDL_Window* window) {
    const char* value = SDL_getenv("XDG_CURRENT_DESKTOP");
    std::string_view desktop = value ? value : "";
    std::unique_ptr<TitleBar> bar;
    if (!desktop.contains("Hyprland")) {
#ifdef GUI_PLASMA
        if (desktop.contains("KDE"))
            bar = plasmaBar();
#endif
        if (!bar)
            bar = gtkBar();
    }
    return std::make_unique<LinuxFrame>(window, std::move(bar));
}
} // namespace gui
