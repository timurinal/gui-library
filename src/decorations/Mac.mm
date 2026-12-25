#include "../Decorations.h"
#import <AppKit/AppKit.h>
#include <stdexcept>

namespace gui {
namespace {
NSWindow* native(SDL_Window* window) {
    return (__bridge NSWindow*)SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
}
} // namespace

class MacFrame final : public Decorations {
    SDL_Window* window_;
    int height_{};
    BOOL transparent_;
    NSWindowTitleVisibility visibility_;
    bool fullSize_;

  public:
    explicit MacFrame(SDL_Window* window) : window_(window) {
        NSWindow* ns = native(window_);
        if (!ns)
            throw std::runtime_error("AppKit window unavailable");
        transparent_ = ns.titlebarAppearsTransparent;
        visibility_ = ns.titleVisibility;
        fullSize_ = (ns.styleMask & NSWindowStyleMaskFullSizeContentView) != 0;
        ns.styleMask |= NSWindowStyleMaskFullSizeContentView;
        ns.titlebarAppearsTransparent = YES;
        ns.titleVisibility = NSWindowTitleHidden;
    }
    ~MacFrame() override {
        NSWindow* ns = native(window_);
        ns.titlebarAppearsTransparent = transparent_;
        ns.titleVisibility = visibility_;
        if (!fullSize_)
            ns.styleMask &= ~NSWindowStyleMaskFullSizeContentView;
    }

    float prepare(float) override {
        NSWindow* ns = native(window_);
        height_ = (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN)
                      ? 0
                      : int((NSHeight(ns.contentView.bounds) - NSMaxY(ns.contentLayoutRect)) *
                            ns.backingScaleFactor);
        return height_;
    }

    void draw(Canvas canvas) override {
        canvas.origin.y = 0;
        canvas.fillRect({0, 0, canvas.size.x, float(height_)}, {36, 40, 54});
    }
};
std::unique_ptr<Decorations> createDecorations(SDL_Window* window) {
    return std::make_unique<MacFrame>(window);
}
} // namespace gui
