#include "rendering/Viewport.h"
#ifdef GUI_OPENGL
#include "rendering/OpenGL.h"
#endif
#include "DockInput.h"
#include <cmath>
#include "Editor.h"
#include "rendering/Effects.h"
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace gui {
struct Target {
    std::string id;
    Rect bounds; // canvas units
    bool focusable = false;
    Rect clip; // canvas units; zero size means unclipped
    Cursor cursor = Cursor::Default;
};
struct AnimTrack {
    std::uint32_t prop = 0;
    float start = 0, duration = 0; // milliseconds
    Easing easing;
    Look from, to;
};
struct AnimState {
    Look current, target;
    std::vector<TransitionSpec> transitions;
    std::vector<AnimTrack> tracks;
    std::string animName;
    double animStart = 0;
    std::uint64_t seen = 0;
};
constexpr std::uint32_t kAnimProps[] = {MaskInk,   MaskBg,    MaskBorder, MaskRadius,
                                        MaskShadow, MaskBlur, MaskGlass, MaskOpacity};
constexpr std::uint32_t kAnimatableMask =
    MaskInk | MaskBg | MaskBorder | MaskRadius | MaskShadow | MaskBlur | MaskGlass | MaskOpacity;
const TransitionSpec* transitionFor(const std::vector<TransitionSpec>& specs, std::uint32_t prop) {
    const char* name = prop == MaskInk      ? "color"
                       : prop == MaskBg     ? "background"
                       : prop == MaskBorder ? "border"
                       : prop == MaskRadius ? "border-radius"
                       : prop == MaskShadow ? "box-shadow"
                       : prop == MaskBlur   ? "backdrop-filter"
                       : prop == MaskGlass  ? "glass"
                                            : "opacity";
    for (const auto& spec : specs)
        if (spec.property == "all" || spec.property == name)
            return &spec;
    return nullptr;
}
Look applyKeyframesTo(const Look& base, const std::vector<KeyframeStop>& stops, float pos,
                      const Easing& easing) {
    if (stops.empty())
        return base;
    std::uint32_t props = 0;
    for (const auto& stop : stops)
        props |= stop.look.setMask & kAnimatableMask;
    Look result = base;
    if (!props)
        return result;
    const KeyframeStop* a = &stops.front();
    const KeyframeStop* b = &stops.front();
    if (pos <= stops.front().offset)
        a = b = &stops.front();
    else if (pos >= stops.back().offset)
        a = b = &stops.back();
    else {
        for (size_t i = 0; i + 1 < stops.size(); ++i)
            if (pos >= stops[i].offset && pos <= stops[i + 1].offset) {
                a = &stops[i];
                b = &stops[i + 1];
                break;
            }
    }
    float span = b->offset - a->offset;
    float t = span > 1e-6f ? (pos - a->offset) / span : 1.f;
    float e = easing(t);
    for (std::uint32_t prop : kAnimProps) {
        if (!(props & prop))
            continue;
        Look va = base, vb = base;
        if (a->look.setMask & prop)
            copyLookProp(va, a->look, prop);
        if (b->look.setMask & prop)
            copyLookProp(vb, b->look, prop);
        Look mixed = mixLookProp(va, vb, prop, e);
        copyLookProp(result, mixed, prop);
    }
    return result;
}
struct View {
    Window window;
    std::optional<SDLGpuRenderer> gpu;
#ifdef GUI_OPENGL
    OpenGLSurface* gl{};
    auto& compositor() {
        if (!gl->state)
            gl->state = std::make_unique<OpenGLSurface::State>();
        return *gl->state;
    }
#endif
    std::map<std::string, ViewportBuffer> viewports;
    std::set<std::string> activeViewports;
    Context context;
    Update update, afterDraw, titleBar;
    std::vector<Menu> menus;
    std::map<std::string, Editor> editors;
    std::map<std::string, std::pair<int, int>> tabs;
    std::function<bool()> allow;
    // Keyboard focus: an editor or a focusable target. Empty when nothing has it.
    std::string focus;
    // Show the focus ring. Set by keyboard and programmatic focus, cleared by clicks.
    bool focusVisible = false;
    bool menu = false;
    std::string menuCursor;
    double menuOpened = 0;
    Rect popup{};
    void setFocus(std::string id, bool keyboard = true) {
        space.clear();
        focus = std::move(id);
        focusVisible = keyboard && !focus.empty();
        if (editors.contains(focus))
            SDL_StartTextInput(window.nativeHandle());
        else
            SDL_StopTextInput(window.nativeHandle());
        dirty = true;
    }
    bool dirty = true, closed = false;
    std::vector<Target> targets;
    std::string hover, pressed, click;
    // Button held with Space, which activates on release like a mouse click.
    std::string space;
    // Field that received Enter. Like click, it lasts until the next frame's widget calls.
    std::string submit;
    std::string drag, drop, middle;
    Uint64 scrollAt{};
    // SDL rounds each drawable axis independently at fractional scales.
    Vec2 pointer{};
    std::optional<Rect> preview;
    std::string justPressed, justReleased;
    // Scrollable regions from the last frame, in layout order (inner ones last).
    std::vector<std::pair<Rect, Scroll*>> scrolls;
    // Open Select popup and the choice it made for the widget to pick up next frame.
    struct Dropdown {
        bool open = false;
        std::string id;
        Rect anchor;
        std::vector<std::string> options;
        int cursor = 0;
        double openedAt = 0;
    } dropdown;
    std::map<std::string, Rect> anchors; // last painted rect per Select id
    std::string chosenId;
    int chosenIndex = -1;
    // Animations: frame clock, stylesheet keyframes and per-widget state.
    double now = 0;
    double wakeAt = 0; // next one-shot wake time for caret blinking, 0 when none
    bool windowActive = true;
    std::uint64_t frame = 0;
    bool animating = false;
    const Keyframes* keyframes = nullptr;
    std::unordered_map<std::string, Look> inlineStyles;
    std::map<std::string, AnimState> anims;
    struct Morph {
        Rect from, to, current;
        double start = 0, duration = 0;
        bool valid = false;
        std::uint64_t seen = 0;
    };
    std::map<std::string, Morph> morphs;
    SDL_GPUPresentMode presentMode = SDL_GPU_PRESENTMODE_VSYNC;
    Look animatedLook(const std::string& id, Look target) {
        if (id.empty())
            return target;
        auto [it, inserted] = anims.try_emplace(id);
        AnimState& st = it->second;
        // A widget that was not drawn last frame starts fresh: replay its
        // entrance animations and do not animate from a stale hover/active look.
        bool reappeared = !inserted && st.seen + 1 < frame;
        if (reappeared)
            st.animName.clear();
        st.seen = frame;
        bool changed = inserted;
        if (inserted || reappeared) {
            st.tracks.clear();
            st.current = target;
            st.target = target;
            st.transitions = target.transitions;
        } else {
            for (std::uint32_t prop : kAnimProps) {
                if (!lookDiffers(st.target, target, prop))
                    continue;
                changed = true;
                const TransitionSpec* spec = transitionFor(target.transitions, prop);
                if (spec && spec->duration > 0) {
                    AnimTrack track;
                    track.prop = prop;
                    track.start = float(now) + spec->delay;
                    track.duration = spec->duration;
                    track.easing = spec->easing;
                    track.from = st.current;
                    track.to = target;
                    std::erase_if(st.tracks, [&](const AnimTrack& t) { return t.prop == prop; });
                    st.tracks.push_back(std::move(track));
                } else {
                    std::erase_if(st.tracks, [&](const AnimTrack& t) { return t.prop == prop; });
                    copyLookProp(st.current, target, prop);
                }
            }
            bool transitionsChanged =
                st.transitions.size() != target.transitions.size() ||
                !std::ranges::equal(st.transitions, target.transitions,
                                    [](const TransitionSpec& x, const TransitionSpec& y) {
                                        return x.property == y.property &&
                                               x.duration == y.duration && x.delay == y.delay &&
                                               x.easing.kind == y.easing.kind;
                                    });
            if (changed) {
                st.target = target;
                if (transitionsChanged)
                    st.transitions = target.transitions;
            } else if (transitionsChanged) {
                st.transitions = target.transitions;
            }
        }
        // Steady state: nothing to interpolate or override.
        if (st.tracks.empty() && !changed && !target.animation.set && st.animName.empty())
            return target;
        if (!st.tracks.empty()) {
            for (auto& track : st.tracks) {
                float p = track.duration > 0
                              ? std::clamp((float(now) - track.start) / track.duration, 0.f, 1.f)
                              : 1.f;
                float e = track.easing(p);
                if (p >= 1.f) {
                    // Settle exactly on the target so stale layers (e.g. removed
                    // shadows) can never leak into a later transient frame.
                    copyLookProp(st.current, track.to, track.prop);
                } else {
                    Look mixed = mixLookProp(track.from, track.to, track.prop, e);
                    copyLookProp(st.current, mixed, track.prop);
                }
            }
            animating = true;
            std::erase_if(st.tracks, [&](const AnimTrack& t) {
                return float(now) - t.start >= t.duration;
            });
        }
        Look result = target;
        if (st.tracks.empty() && !changed && !target.animation.set) {
            if (!st.animName.empty())
                st.animName.clear();
            return target;
        }
        for (std::uint32_t prop : kAnimProps)
            copyLookProp(result, st.current, prop);
        if (target.animation.set && keyframes) {
            auto set = keyframes->sets.find(target.animation.name);
            if (set != keyframes->sets.end() && !set->second.empty()) {
                const auto& spec = target.animation;
                if (st.animName != spec.name) {
                    st.animName = spec.name;
                    st.animStart = now + spec.delay;
                }
                double duration = std::max(1.0, double(spec.duration));
                int iterations = spec.iterations < 0 ? 0 : std::max(1, spec.iterations);
                double elapsed = now - st.animStart;
                double total = spec.iterations < 0 ? std::numeric_limits<double>::infinity()
                                                   : duration * iterations;
                bool running = elapsed < total;
                if (running)
                    animating = true;
                if (elapsed < 0) {
                    if (spec.forwards)
                        result = applyKeyframesTo(result, set->second, 0.f, spec.easing);
                } else if (running || spec.forwards) {
                    double cycle = std::floor(elapsed / duration);
                    float local = float((elapsed - cycle * duration) / duration);
                    if (spec.iterations >= 0 && cycle >= iterations) {
                        local = 1.f;
                        cycle = iterations - 1;
                    }
                    bool reverse = spec.alternate && (std::int64_t(cycle) % 2 != 0);
                    float pos = reverse ? 1.f - local : local;
                    result = applyKeyframesTo(result, set->second, pos, spec.easing);
                }
            }
        } else {
            st.animName.clear();
        }
        return result;
    }
    // Callbacks posted from any thread; run on the UI thread at the top of the loop.
    std::mutex postLock;
    std::vector<std::function<void()>> posted;
    void post(std::function<void()> fn) {
        {
            std::lock_guard lock(postLock);
            posted.push_back(std::move(fn));
        }
        static const Uint32 wake = SDL_RegisterEvents(1);
        if (wake) {
            SDL_Event event{};
            event.type = wake;
            SDL_PushEvent(&event);
        }
    }
    bool runPosted() {
        std::vector<std::function<void()>> tasks;
        {
            std::lock_guard lock(postLock);
            tasks.swap(posted);
        }
        for (auto& fn : tasks)
            fn();
        return !tasks.empty();
    }
    // System cursors created lazily for this window and the shape currently applied.
    std::map<Cursor, SDL_Cursor*> systemCursors;
    Cursor shownCursor = Cursor::Default;
    bool cursorApplied = false;
    ~View() {
        if (!systemCursors.empty()) {
            SDL_SetCursor(nullptr);
            for (auto& [kind, cursor] : systemCursors)
                if (cursor)
                    SDL_DestroyCursor(cursor);
        }
    }
    static SDL_SystemCursor systemCursorId(Cursor kind) {
        switch (kind) {
        case Cursor::Pointer:
            return SDL_SYSTEM_CURSOR_POINTER;
        case Cursor::Text:
            return SDL_SYSTEM_CURSOR_TEXT;
        case Cursor::ResizeHorizontal:
            return SDL_SYSTEM_CURSOR_EW_RESIZE;
        case Cursor::ResizeVertical:
            return SDL_SYSTEM_CURSOR_NS_RESIZE;
        case Cursor::Move:
            return SDL_SYSTEM_CURSOR_MOVE;
        default:
            return SDL_SYSTEM_CURSOR_DEFAULT;
        }
    }
    SDL_Cursor* systemCursor(Cursor kind) {
        if (kind == Cursor::Auto)
            kind = Cursor::Default;
        auto it = systemCursors.find(kind);
        if (it != systemCursors.end())
            return it->second;
        SDL_Cursor* created = SDL_CreateSystemCursor(systemCursorId(kind));
        systemCursors[kind] = created;
        return created;
    }
    void updateCursor() {
        Cursor kind = Cursor::Default;
        if (const Target* t = target(hover); t && t->cursor != Cursor::Auto)
            kind = t->cursor;
        if (cursorApplied && kind == shownCursor)
            return;
        shownCursor = kind;
        cursorApplied = true;
        if (SDL_Cursor* cursor = systemCursor(kind))
            SDL_SetCursor(cursor);
    }
    SDL_Window* owner{};
    Vec2 down{}, ratio{1, 1};
    int minWidth{}, minHeight{};
    float contentScale{};
    void updateSizeLimits() {
        auto* handle = window.nativeHandle();
        float density = SDL_GetWindowPixelDensity(handle);
        if (density <= 0)
            return;
        float factor = SDL_GetWindowDisplayScale(handle) / density;
        if (factor > 0 && factor != contentScale) {
            SDL_SetWindowMinimumSize(handle, std::lround(minWidth * factor),
                                     std::lround(minHeight * factor));
            contentScale = factor;
        }
    }
    std::set<std::string> draggable;
    std::shared_ptr<cairo_surface_t> surface;
    void metrics() {
        int w, h, pw, ph;
        auto* handle = window.nativeHandle();
        if (SDL_GetWindowSize(handle, &w, &h) && SDL_GetWindowSizeInPixels(handle, &pw, &ph) &&
            w > 0 && h > 0) {
            float scale = SDL_GetWindowDisplayScale(handle);
            if (scale > 0)
                ratio = {pw / (w * scale), ph / (h * scale)};
        }
    }
    View(const char* title, WindowOptions o)
        : window(title, o.width, o.height,
                 SDL_WINDOW_HIGH_PIXEL_DENSITY | (o.openGL ? SDL_WINDOW_OPENGL : 0) |
                     (o.resizable ? SDL_WINDOW_RESIZABLE : 0) |
                     (o.decorations == DecorationMode::Borderless ? SDL_WINDOW_BORDERLESS : 0),
                 o.utilityParent) {
        if (o.openGL) {
#ifdef GUI_OPENGL
            gl = o.openGL;
#else
            throw std::runtime_error("OpenGL compositor unavailable");
#endif
        } else
            gpu.emplace(window);
        if (gpu) {
            SDL_GPUPresentMode wanted = o.presentMode == PresentMode::Mailbox
                                            ? SDL_GPU_PRESENTMODE_MAILBOX
                                        : o.presentMode == PresentMode::Immediate
                                            ? SDL_GPU_PRESENTMODE_IMMEDIATE
                                            : SDL_GPU_PRESENTMODE_VSYNC;
            auto* handle = window.nativeHandle();
            if (wanted != SDL_GPU_PRESENTMODE_VSYNC &&
                !SDL_WindowSupportsGPUPresentMode(gpu->device(), handle, wanted))
                wanted = SDL_GPU_PRESENTMODE_VSYNC;
            presentMode = wanted;
            if (wanted != SDL_GPU_PRESENTMODE_VSYNC)
                SDL_SetGPUSwapchainParameters(gpu->device(), handle, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                              wanted);
        }
        owner = o.utilityParent;
        minWidth = o.minWidth;
        minHeight = o.minHeight;
        updateSizeLimits();
        if (contentScale > 0 && std::abs(contentScale - 1) > .01f)
            SDL_SetWindowSize(window.nativeHandle(), std::lround(o.width * contentScale),
                              std::lround(o.height * contentScale));
        if (o.decorations == DecorationMode::ClientSideDecorations)
            window.enable(WindowFlags::ClientSideDecorations);
    }
    static bool visible(const Target& t) {
        if (t.bounds.width <= 0 || t.bounds.height <= 0)
            return false;
        if (t.clip.width <= 0 || t.clip.height <= 0)
            return true;
        return t.bounds.x < t.clip.x + t.clip.width && t.clip.x < t.bounds.x + t.bounds.width &&
               t.bounds.y < t.clip.y + t.clip.height && t.clip.y < t.bounds.y + t.bounds.height;
    }
    std::string hit(float x, float y) {
        x *= ratio.x;
        y *= ratio.y;
        for (auto it = targets.rbegin(); it != targets.rend(); ++it) {
            const auto& r = it->bounds;
            const auto& clip = it->clip;
            if (clip.width > 0 && clip.height > 0 &&
                (x < clip.x || y < clip.y || x >= clip.x + clip.width ||
                 y >= clip.y + clip.height))
                continue;
            if (x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height)
                return it->id;
        }
        return {};
    }
    const Target* target(const std::string& id) const {
        for (auto it = targets.rbegin(); it != targets.rend(); ++it)
            if (it->id == id)
                return &*it;
        return nullptr;
    }
    bool isEditor() const { return editors.contains(focus); }
    // Tab and Shift+Tab visit buttons and fields in layout order.
    void traverse(bool backward) {
        const int n = int(targets.size());
        int at = backward ? 0 : -1;
        for (int i = 0; i < n; ++i)
            if (targets[i].id == focus)
                at = i;
        for (int k = 1; k <= n; ++k) {
            auto& t = targets[(at + (backward ? n - k : k)) % n];
            if (t.focusable && visible(t)) {
                setFocus(t.id);
                return;
            }
        }
    }
    std::vector<std::string> menuItems() const {
        std::vector<std::string> ids;
        for (auto& m : menus)
            for (auto& a : m.actions)
                ids.push_back("menu." + m.name + "." + a.label);
        return ids;
    }
    void event(const SDL_Event& e) {
        if (!window.processEvent(context, e)) {
            closed = !allow || allow();
            return;
        }
        if (e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
            updateSizeLimits();
        if (e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED ||
            e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_RESIZED ||
            e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED)
            metrics();
        if (e.type == SDL_EVENT_MOUSE_MOTION) {
            auto next = hit(e.motion.x, e.motion.y);
            Vec2 point{e.motion.x * ratio.x, e.motion.y * ratio.y};
            pointer = point;
            if (menu && next.starts_with("menu."))
                menuCursor.clear();
            if (editors.contains(pressed)) {
                auto& queue = editors[pressed].events;
                if (!queue.empty() && queue.back().extend)
                    queue.pop_back();
                queue.push_back({.point = point, .extend = true});
                dirty = true;
            }
            if (drag.empty() && draggable.contains(pressed) &&
                std::hypot(point.x - down.x, point.y - down.y) > 5) {
                drag = pressed;
                scrollAt = 0;
                dirty = true;
            }
            dirty |= !drag.empty() || viewports.contains(next) || hover != next ||
                     (e.motion.y * ratio.y < context.manual().origin.y / context.automatic().scale);
            hover = std::move(next);
            updateCursor();
            return;
        }
        if (e.type == SDL_EVENT_KEY_UP) {
            if (e.key.key == SDLK_SPACE && !space.empty()) {
                click = space;
                space.clear();
                dirty = true;
            }
            return;
        }
        bool editor = isEditor();
        // Printable keys reach a focused field as text input instead.
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key >= 32 && e.key.key <= 126 &&
            !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) && !(e.key.key == SDLK_SPACE && !editor))
            return;
        dirty = true;
        if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
            hover.clear();
            updateCursor();
        }
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            drag = pressed = hover = space = "";
            menuCursor.clear();
            menu = false;
            dropdown.open = false;
            windowActive = false;
            updateCursor();
        }
        if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
            windowActive = true;
            double t = double(SDL_GetTicksNS()) / 1e6;
            for (auto& [fieldId, ed] : editors)
                ed.caretEpoch = t;
        }
        if (e.type == SDL_EVENT_KEY_DOWN) {
            if (e.key.key == SDLK_ESCAPE) {
                drag.clear();
                pressed.clear();
                space.clear();
                menuCursor.clear();
                menu = false;
                dropdown.open = false;
                return;
            }
            if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))
                for (auto& m : menus)
                    for (auto& a : m.actions)
                        if (a.shortcut && a.shortcut == e.key.key &&
                            !(e.key.mod & SDL_KMOD_SHIFT)) {
                            menu = false;
                            menuCursor.clear();
                            a.invoke();
                            return;
                        }
            bool enter = e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER;
            bool shift = e.key.mod & SDL_KMOD_SHIFT, ctrl = e.key.mod & SDL_KMOD_CTRL;
            if (menu) {
                if (e.key.key == SDLK_TAB || e.key.key == SDLK_LEFT || e.key.key == SDLK_RIGHT) {
                    menuCursor.clear();
                    menu = false;
                } else {
                    // The open popup owns the keyboard: arrows move, Return picks.
                    auto items = menuItems();
                    auto current = std::ranges::find(items, menuCursor.empty() ? hover : menuCursor);
                    auto n = int(items.size());
                    if ((e.key.key == SDLK_DOWN || e.key.key == SDLK_UP) && n) {
                        int at = current == items.end() ? (e.key.key == SDLK_UP ? 0 : -1)
                                                        : int(current - items.begin());
                        menuCursor = items[(at + (e.key.key == SDLK_DOWN ? 1 : -1) + n) % n];
                    } else if (enter && current != items.end())
                        click = *current;
                    return;
                }
            }
            if (dropdown.open) {
                int n = int(dropdown.options.size());
                if (e.key.key == SDLK_UP || e.key.key == SDLK_DOWN) {
                    if (n)
                        dropdown.cursor =
                            (dropdown.cursor + (e.key.key == SDLK_DOWN ? 1 : -1) + n) % n;
                    return;
                }
                if (enter || e.key.key == SDLK_SPACE) {
                    if (n) {
                        chosenId = dropdown.id;
                        chosenIndex = dropdown.cursor;
                    }
                    dropdown.open = false;
                    return;
                }
                if (e.key.key != SDLK_TAB)
                    return;
                dropdown.open = false; // Tab closes the list and moves focus on
            }
            if (e.key.key == SDLK_TAB && (!editor || ctrl || !editors[focus].tabIndent)) {
                traverse(shift);
                return;
            }
            if (editor) {
                if (enter && !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) &&
                    (!editors[focus].multiline || (editors[focus].submitOnEnter && !shift))) {
                    submit = focus;
                    return;
                }
                editors[focus].events.push_back({e.key.key, e.key.mod});
            } else if (auto* focused = target(focus);
                       focused && focused->focusable &&
                       !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_ALT))) {
                // Return fires on press. Space fires on release so it can be held.
                if (enter && !e.key.repeat)
                    click = focus;
                else if (e.key.key == SDLK_SPACE)
                    space = focus;
            }
        }
        if (e.type == SDL_EVENT_TEXT_INPUT && editor && !menu && !dropdown.open)
            editors[focus].events.push_back({.insert = e.text.text});
        if (e.type == SDL_EVENT_MOUSE_WHEEL) {
            if (editors.contains(hover)) {
                editors[hover].scroll -= e.wheel.y * 42;
            } else if (e.wheel.y != 0) {
                Vec2 p{e.wheel.mouse_x * ratio.x, e.wheel.mouse_y * ratio.y};
                // Innermost scrollable region under the pointer wins.
                for (auto it = scrolls.rbegin(); it != scrolls.rend(); ++it) {
                    auto& r = it->first;
                    if (p.x >= r.x && p.y >= r.y && p.x < r.x + r.width && p.y < r.y + r.height) {
                        auto* s = it->second;
                        s->offset -= e.wheel.y * 48;
                        s->wheeled = true;
                        if (e.wheel.y > 0)
                            s->atEnd = false;
                        dirty = true;
                        break;
                    }
                }
            }
        }
        if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_MIDDLE)
            middle = hit(e.button.x, e.button.y);
        if ((e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
            e.button.button == SDL_BUTTON_LEFT) {
            pointer = {e.button.x * ratio.x, e.button.y * ratio.y};
            hover = hit(e.button.x, e.button.y);
            updateCursor();
            if (e.type == SDL_EVENT_MOUSE_BUTTON_UP)
                justReleased = pressed;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                if (menu && !hover.starts_with("menu.")) {
                    menu = false;
                    pressed.clear();
                    return;
                }
                if (dropdown.open && !hover.starts_with("select.")) {
                    dropdown.open = false;
                    pressed.clear();
                    dirty = true;
                    return;
                }
                down = {e.button.x * ratio.x, e.button.y * ratio.y};
                space.clear();
                justPressed = pressed = hover;
                // Focus follows the mouse: fields and buttons take it, anything else releases it.
                if (editors.contains(hover)) {
                    setFocus(hover, false);
                    editors[focus].events.push_back({.point = down});
                } else if (auto* t = target(hover); t && t->focusable) {
                    setFocus(hover, false);
                } else {
                    setFocus({}, false);
                }
            } else if (!drag.empty()) {
                drop = hover.empty() ? "#outside" : hover;
                pressed.clear();
            } else if (std::exchange(pressed, {}) == hover)
                click = hover;
        }
    }
};
namespace {
struct Frame {
    View& view;
    cairo_t* cr;
    const StyleSheetData* sheet;
    Layout root = gui::Column(Style{}, {});
    Layout* parent = &root;
    int next = 0;
};
Look parseLook(const char* css) {
    Look l;
    l.apply(css);
    return l;
}
thread_local Frame* current = nullptr;
Look style(std::string type, const Options& o, const std::string& id = {}) {
    auto& v = current->view;
    const StyleSheetData& sheet = *current->sheet;
    static const Look searchDefault =
        parseLook("background:#ffffff;border:1px solid #dee1eb;border-radius:10");
    static const Look editorDefault =
        parseLook("background:#ffffff;font-family:Monospace;font-size:16");
    static const Look headingDefault = parseLook("font-size:24;font-weight:700");
    static const Look buttonDefault =
        parseLook("background:#eceef4;border-radius:10;text-align:center;font-weight:500");
    static const Look windowDefault = parseLook("background:#f7f8fb");
    static const Look tabDefault = parseLook("background:#e1e5f3;color:#354398");
    static const Look primaryDefault = parseLook("background:#535dda;color:#fff");
    static const Look cardDefault = parseLook("background:#fff;border:1px solid #e3e6ef;"
                                              "border-radius:22;box-shadow:0 8 22 #28345912");
    Look l;
    if (type == "SearchBox")
        mergeLook(l, searchDefault);
    if (type == "TextEditor")
        mergeLook(l, editorDefault);
    if (type == "Heading")
        mergeLook(l, headingDefault);
    if (type == "Button")
        mergeLook(l, buttonDefault);
    if (type == "Window")
        mergeLook(l, windowDefault);
    auto applyRules = [&](const auto& bucket, const std::string& key) {
        if (key.empty())
            return;
        if (auto it = bucket.find(key); it != bucket.end())
            for (const Look& rule : it->second)
                mergeLook(l, rule);
    };
    applyRules(sheet.typeRules, type);
    if (o.className == "tab" || o.className == "selected")
        mergeLook(l, tabDefault);
    if (o.className == "primary")
        mergeLook(l, primaryDefault);
    if (o.className == "card")
        mergeLook(l, cardDefault);
    applyRules(sheet.classRules, o.className);
    applyRules(sheet.idRules, id);
    if (!o.css.empty()) {
        auto it = v.inlineStyles.find(o.css);
        if (it == v.inlineStyles.end()) {
            if (v.inlineStyles.size() > 1024)
                v.inlineStyles.clear();
            Look parsed;
            parsed.apply(o.css);
            it = v.inlineStyles.emplace(o.css, std::move(parsed)).first;
        }
        mergeLook(l, it->second);
    }
    bool stateStyle = false, focusStyle = false;
    auto applyStates = [&](const auto& bucket, const std::string& key) {
        if (key.empty() || id.empty())
            return;
        auto it = bucket.find(key);
        if (it == bucket.end())
            return;
        for (const auto& rule : it->second) {
            bool match = (rule.hover && !o.disabled && v.hover == id) ||
                         (rule.active && !o.disabled && (v.pressed == id || v.space == id)) ||
                         (rule.focus && v.focus == id);
            if (!match)
                continue;
            mergeLook(l, rule.look);
            stateStyle = true;
            focusStyle |= rule.focus;
        }
    };
    applyStates(sheet.typeStates, type);
    applyStates(sheet.classStates, o.className);
    applyStates(sheet.idStates, id);
    // Buttons without state rules still answer the pointer.
    if (!stateStyle && type == "Button" && !o.disabled && !id.empty() &&
        (v.hover == id || v.space == id)) {
        bool down = v.pressed == id || v.space == id;
        auto tint = [&](Uint8 c) { return Uint8(c * (down ? 0.82 : 0.94)); };
        if (!l.bg.a)
            l.bg = l.ink.r > 180 ? Color{63, 68, 88} : Color{226, 230, 241};
        else
            l.bg = {tint(l.bg.r), tint(l.bg.g), tint(l.bg.b), l.bg.a};
    }
    // Keyboard focus shows the default ring unless the sheet styles :focus.
    // Single-line fields always show it; their caret alone is easy to miss.
    l.focus = !id.empty() && v.focus == id && !focusStyle && (v.focusVisible || type == "SearchBox");
    return l;
}
Rect bounds(Canvas c, float pad = 0) {
    return {c.origin.x / c.scale - pad, c.origin.y / c.scale - pad, c.size.x + pad * 2,
            c.size.y + pad * 2};
}
Rect clipUnit(const Canvas& c) {
    if (c.clip.width <= 0 || c.clip.height <= 0)
        return {};
    return {c.clip.x / c.scale, c.clip.y / c.scale, c.clip.width / c.scale,
            c.clip.height / c.scale};
}
Rect intersectClip(Rect a, Rect b) {
    if (a.width <= 0 || a.height <= 0)
        return b;
    if (b.width <= 0 || b.height <= 0)
        return a;
    float x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    float r = std::min(a.x + a.width, b.x + b.width),
          bottom = std::min(a.y + a.height, b.y + b.height);
    return {x, y, std::max(0.f, r - x), std::max(0.f, bottom - y)};
}
// Narrows painting to the canvas clip (physical pixels) for both cairo and the
// GPU effects. Pending text is flushed before a clip changes, so text drawn
// outside a scroll view keeps its own unbounded clip.
struct ScopedPaint {
    cairo_t* cr;
    Effects* fx;
    Rect outer;
    bool saved = false;
    ScopedPaint(cairo_t* cr, const Canvas& c) : cr(cr), fx(Effects::get(cr)), outer(fx->clip) {
        bool same = c.clip.x == outer.x && c.clip.y == outer.y && c.clip.width == outer.width &&
                    c.clip.height == outer.height;
        if (!same)
            fx->flush(cr);
        if (c.clip.width > 0 && c.clip.height > 0) {
            cairo_save(cr);
            cairo_identity_matrix(cr);
            cairo_rectangle(cr, c.clip.x, c.clip.y, c.clip.width, c.clip.height);
            cairo_clip(cr);
            cairo_scale(cr, c.scale, c.scale);
            saved = true;
        }
        fx->clip = c.clip;
    }
    ~ScopedPaint() {
        fx->clip = outer;
        if (saved)
            cairo_restore(cr);
    }
};
void group(bool row, Options o, Content f) {
    auto& frame = *current;
    Style s{o.width, o.height, o.padding, o.gap};
    s.align = o.align;
    Layout node = row ? gui::Row(s, {}) : gui::Column(s, {});
    auto l = style(row ? "Row" : "Column", o, o.id);
    if (!o.id.empty())
        l = frame.view.animatedLook(o.id, l);
    node.paint = [l, p = o.padding](Canvas c) {
        ScopedPaint paint(current->cr, c);
        l.panel(current->cr, bounds(c, p));
    };
    auto* parent = std::exchange(frame.parent, &node);
    f();
    frame.parent = parent;
    parent->children.push_back(std::move(node));
}
bool label(std::string type, std::string text, Options o) {
    auto& frame = *current;
    bool button = type == "Button";
    std::string id = o.id.empty() ? (button ? text : type) + "##" + std::to_string(frame.next++)
                                  : o.id;
    auto l = style(type, o, id);
    l = frame.view.animatedLook(id, l);
    l.wrap = o.wrap;
    if (button && o.disabled) {
        l.ink.a = Uint8(l.ink.a * 3 / 5);
        l.bg.a = Uint8(l.bg.a / 2);
        l.edge.a = Uint8(l.edge.a / 2);
        l.shadows.clear();
        l.focus = false;
    }
    auto size = l.label(frame.cr, text);
    if (button) {
        size.x = std::max(40.f, size.x + 28);
        size.y = std::max(38.f, size.y + 16);
    }
    Layout box = Box({.width = o.width, .height = o.height, .padding = o.padding,
                      .maxWidth = o.maxWidth},
                     size, [=](Canvas c) {
        ScopedPaint paint(current->cr, c);
        auto r = bounds(c, o.padding);
        l.panel(current->cr, r);
        auto content = bounds(c);
        if (button && !l.center) {
            content.x += 12;
            content.width -= 24;
        }
        l.label(current->cr, text, content);
        if (button && !o.disabled)
            current->view.targets.push_back(
                {id, r, o.focusable, clipUnit(c),
                 o.cursor == Cursor::Auto ? Cursor::Pointer : o.cursor});
    });
    if (o.wrap && !button) {
        // Wrapped text reports its height for whatever width layout assigns it.
        box.reflow = [measure = l, text, cr = frame.cr](float width) {
            return measure.label(cr, text, {0, 0, width > 0 ? width : 0, 0});
        };
    }
    frame.parent->children.push_back(std::move(box));
    if (button && !o.disabled && frame.view.click == id) {
        frame.view.click.clear();
        frame.view.dirty = true;
        return true;
    }
    return false;
}
void render(View& view, const StyleSheetData* sheet) {
    view.dirty = false;
    view.now = double(SDL_GetTicksNS()) / 1e6;
    view.wakeAt = 0;
    view.animating = false;
    view.keyframes = &sheet->keyframes;
    ++view.frame;
    view.window.beginFrame(view.context);
    auto canvas = view.context.automatic();
    int w = std::lround(canvas.size.x * canvas.scale),
        h = std::lround(canvas.size.y * canvas.scale + canvas.origin.y);
    if (w <= 0 || h <= 0)
        return;
    view.metrics();
    auto& surface = view.surface;
    if (!surface || cairo_image_surface_get_width(surface.get()) != w ||
        cairo_image_surface_get_height(surface.get()) != h)
        surface.reset(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h), cairo_surface_destroy);
    std::unique_ptr<cairo_t, decltype(&cairo_destroy)> cr(cairo_create(surface.get()),
                                                          cairo_destroy);
    if (cairo_status(cr.get()) != CAIRO_STATUS_SUCCESS)
        throw std::runtime_error("Cannot allocate UI surface");
    Effects effects;
    effects.attach(cr.get());
    Frame frame{view, cr.get(), sheet};
    current = &frame;
    struct Reset {
        ~Reset() { current = nullptr; }
    } reset;
    cairo_set_operator(frame.cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(frame.cr);
    cairo_set_operator(frame.cr, CAIRO_OPERATOR_OVER);
    if (canvas.scale != std::floor(canvas.scale)) {
        auto* options = cairo_font_options_create();
        cairo_font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_OFF);
        cairo_set_font_options(frame.cr, options);
        cairo_font_options_destroy(options);
    }
    cairo_scale(frame.cr, canvas.scale, canvas.scale);
    style("Window", {}).panel(frame.cr, {0, 0, w / canvas.scale, h / canvas.scale});
    view.targets.clear();
    view.scrolls.clear();
    view.activeViewports.clear();
    view.draggable.clear();
    for (auto& callback : view.titleBar.callbacks)
        callback();
    for (auto& callback : view.update.callbacks)
        callback();
    canvas.layout(std::move(frame.root));
    if (view.preview) {
        auto r = *view.preview;
        cairo_rectangle(frame.cr, r.x, r.y, r.width, r.height);
        source(frame.cr, {85, 120, 242, 78});
        cairo_fill_preserve(frame.cr);
        source(frame.cr, {73, 97, 213});
        cairo_set_line_width(frame.cr, 2);
        cairo_stroke(frame.cr);
        view.preview.reset();
    }
    if (view.menu) {
        float raw = std::clamp(float((view.now - view.menuOpened) / 160.0), 0.f, 1.f);
        Easing ease;
        ease.kind = Easing::EaseOut;
        float appear = ease(raw);
        if (raw < 1)
            view.animating = true;
        float x = view.popup.x, y = view.popup.y + (1 - appear) * 7;
        int rows = 0;
        for (auto& m : view.menus)
            rows += 1 + int(m.actions.size());
        float step = std::min(31.f, (canvas.size.y - 64) / std::max(1, rows));
        Look bg;
        bg.apply("background:#ffffffe6;border-radius:14;border:1px solid #ffffffcc;"
                 "box-shadow:0 2px 6px #15234714, 0 12px 34px #1523472a;"
                 "backdrop-filter:blur(18px) saturate(1.5)");
        bg.opacity = appear;
        bg.panel(frame.cr, {x, y, 222, rows * step + 16});
        y += 8;
        for (auto& m : view.menus) {
            Look section;
            section.apply("font-size:12;font-weight:700;color:#78829a");
            section.opacity = appear;
            section.label(frame.cr, m.name, {x + 16, y, 180, step});
            y += step;
            for (auto& action : m.actions) {
                std::string id = "menu." + m.name + "." + action.label;
                Rect r{x + 6, y, 210, step};
                view.targets.push_back({id, r, false, {}, Cursor::Pointer});
                Look item;
                item.font = 14;
                if (view.hover == id || view.menuCursor == id) {
                    item.apply("background:#e9edfa;border-radius:7");
                    item.opacity = appear;
                    item.panel(frame.cr, r);
                }
                item.opacity = appear;
                item.label(frame.cr, action.label, {x + 16, y, 148, step});
                if (action.shortcut)
                    section.label(frame.cr, std::string("Ctrl+") + SDL_GetKeyName(action.shortcut),
                                  {x + 156, y, 64, step});
                if (view.click == id) {
                    view.menu = false;
                    view.dirty = true;
                    action.invoke();
                }
                y += step;
            }
        }
    }
    if (view.dropdown.open) {
        auto& dd = view.dropdown;
        float raw = std::clamp(float((view.now - dd.openedAt) / 160.0), 0.f, 1.f);
        Easing ease;
        ease.kind = Easing::EaseOut;
        float appear = ease(raw);
        if (raw < 1)
            view.animating = true;
        int n = int(dd.options.size());
        float step = 30, width = std::max(dd.anchor.width, 150.f);
        float x = dd.anchor.x, y = dd.anchor.y + dd.anchor.height + 4 + (1 - appear) * 7;
        float height = n * step + 8;
        if (x + width > canvas.size.x - 8)
            x = std::max(8.f, canvas.size.x - width - 8);
        if (y + height > canvas.size.y - 8)
            y = std::max(8.f, dd.anchor.y - height - 4);
        Look bg;
        bg.apply("background:#ffffffe6;border-radius:14;border:1px solid #ffffffcc;"
                 "box-shadow:0 2px 6px #15234714, 0 12px 34px #1523472a;"
                 "backdrop-filter:blur(18px) saturate(1.5)");
        bg.opacity = appear;
        bg.panel(frame.cr, {x, y, width, height});
        for (int i = 0; i < n; ++i) {
            std::string itemId = "select." + dd.id + "." + std::to_string(i);
            Rect r{x + 4, y + 4 + i * step, width - 8, step};
            view.targets.push_back({itemId, r, false, {}, Cursor::Pointer});
            Look item;
            item.font = 14;
            item.opacity = appear;
            if (view.hover == itemId || dd.cursor == i) {
                item.apply("background:#e9edfa;border-radius:8");
                item.opacity = appear;
                item.panel(frame.cr, r);
                item.opacity = appear;
            }
            item.label(frame.cr, dd.options[i], {x + 12, r.y, width - 24, step});
            if (view.click == itemId) {
                view.chosenId = dd.id;
                view.chosenIndex = i;
                dd.open = false;
                view.dirty = true;
                view.click.clear();
            }
        }
    }
    if (!view.drop.empty()) {
        view.drag.clear();
        view.drop.clear();
        view.dirty = true;
    }
    if (view.frame % 300 == 0) {
        std::erase_if(view.anims, [&](auto& entry) { return view.frame - entry.second.seen > 300; });
        std::erase_if(view.morphs,
                      [&](auto& entry) { return view.frame - entry.second.seen > 300; });
    }
    if (!view.hover.empty() && !view.target(view.hover))
        view.hover.clear();
    view.updateCursor();
    if (view.animating)
        view.dirty = true; // keep frames coming while something is moving
    view.justPressed.clear();
    view.justReleased.clear();
    view.middle.clear();
    view.click.clear();
    view.submit.clear();
    view.window.endFrame(view.context);
    cairo_identity_matrix(frame.cr);
    for (auto [r, color, clip] : view.context.drawList().commands()) {
        cairo_save(frame.cr);
        if (clip.width > 0 && clip.height > 0) {
            cairo_rectangle(frame.cr, clip.x, clip.y, clip.width, clip.height);
            cairo_clip(frame.cr);
        }
        source(frame.cr, color);
        cairo_rectangle(frame.cr, r.x, r.y, r.width, r.height);
        cairo_fill(frame.cr);
        cairo_restore(frame.cr);
    }
    cairo_surface_flush(surface.get());
#ifdef GUI_OPENGL
    if (view.gl)
        view.compositor().present(effects, surface.get());
    else
#endif
        view.gpu->compositor().present(view.window.nativeHandle(), effects, surface.get());
    std::erase_if(view.viewports,
                  [&](auto& item) { return !view.activeViewports.contains(item.first); });
    for (auto& callback : view.afterDraw.callbacks)
        callback();
}
} // namespace
void Row(Options o, Content f) { group(true, o, f); }
void Column(Options o, Content f) { group(false, o, f); }
void Spacer() { current->parent->children.push_back(Box({})); }
void Center(Content f) {
    Column({.width = Fill(), .height = Fill()}, [&] {
        Spacer();
        Row({.width = Fill()}, [&] {
            Spacer();
            f();
            Spacer();
        });
        Spacer();
    });
}
void Heading(std::string s, Options o) { label("Heading", s, o); }
void Text(std::string s, Options o) { label("Text", s, o); }
bool Button(std::string s, Options o) { return label("Button", s, o); }
bool Clickable(std::string id, Options o, Content f) {
    auto& frame = *current;
    o.id = id;
    Layout node = gui::Column(Style{.width = o.width, .height = o.height, .padding = o.padding,
                                    .gap = o.gap, .maxWidth = o.maxWidth},
                              {});
    auto l = style("Button", o, id);
    l = frame.view.animatedLook(id, l);
    if (o.disabled) {
        l.ink.a = Uint8(l.ink.a * 3 / 5);
        l.bg.a = Uint8(l.bg.a / 2);
        l.edge.a = Uint8(l.edge.a / 2);
        l.shadows.clear();
        l.focus = false;
    }
    node.paint = [l, id, pad = o.padding, focusable = o.focusable,
                  disabled = o.disabled, cursor = o.cursor](Canvas c) {
        auto& v = current->view;
        ScopedPaint paint(current->cr, c);
        Rect r = bounds(c, pad);
        l.panel(current->cr, r);
        if (!disabled)
            v.targets.push_back({id, r, focusable, clipUnit(c),
                                 cursor == Cursor::Auto ? Cursor::Pointer : cursor});
    };
    auto* parent = std::exchange(frame.parent, &node);
    f();
    frame.parent = parent;
    parent->children.push_back(std::move(node));
    if (!o.disabled && frame.view.click == id) {
        frame.view.click.clear();
        frame.view.dirty = true;
        return true;
    }
    return false;
}
bool Select(std::string& value, const std::vector<std::string>& items, Options o) {
    auto& frame = *current;
    auto& v = frame.view;
    std::string id = o.id.empty() ? "select" + std::to_string(frame.next++) : o.id;
    o.id = id;
    auto l = style("Button", o, id);
    l = frame.view.animatedLook(id, l);
    if (o.disabled) {
        l.ink.a = Uint8(l.ink.a * 3 / 5);
        l.bg.a = Uint8(l.bg.a / 2);
        l.edge.a = Uint8(l.edge.a / 2);
        l.shadows.clear();
        l.focus = false;
    }
    bool changed = false;
    if (v.chosenId == id) {
        v.chosenId.clear();
        if (v.chosenIndex >= 0 && v.chosenIndex < int(items.size())) {
            value = items[v.chosenIndex];
            changed = true;
            v.dirty = true;
        }
        v.chosenIndex = -1;
    }
    std::string text = value + "  ⌄";
    auto size = l.label(frame.cr, text);
    size.x = std::max(40.f, size.x + 28);
    size.y = std::max(38.f, size.y + 16);
    frame.parent->children.push_back(Box(
        {.width = o.width, .height = o.height, .padding = o.padding}, size, [=, &v](Canvas c) {
            ScopedPaint paint(current->cr, c);
            Rect r = bounds(c, o.padding);
            l.panel(current->cr, r);
            auto content = bounds(c);
            if (!l.center) {
                content.x += 12;
                content.width -= 24;
            }
            l.label(current->cr, text, content);
            if (!o.disabled)
                v.targets.push_back({id, r, o.focusable, clipUnit(c),
                                     o.cursor == Cursor::Auto ? Cursor::Pointer : o.cursor});
            v.anchors[id] = r;
        }));
    if (!o.disabled && v.click == id) {
        v.click.clear();
        v.dirty = true;
        if (v.dropdown.open && v.dropdown.id == id) {
            v.dropdown.open = false;
        } else {
            v.dropdown.open = true;
            v.dropdown.id = id;
            v.dropdown.anchor = v.anchors[id];
            v.dropdown.openedAt = v.now;
            v.dropdown.options = items;
            auto it = std::ranges::find(items, value);
            v.dropdown.cursor = it == items.end() ? 0 : int(it - items.begin());
            v.menu = false;
        }
    }
    return changed;
}
bool Segmented(std::string id, int& selected, const std::vector<std::string>& items, Options o) {
    auto& frame = *current;
    auto& v = frame.view;
    if (items.empty())
        return false;
    if (selected < 0 || selected >= int(items.size()))
        selected = 0;
    Look normalLook = style("Segment", {}, id + ".normal");
    Look activeLook = style("SegmentActive", {}, id + ".active");
    float pad = o.padding, gap = o.gap;
    float height = o.height.mode == Size::Mode::Fixed ? o.height.value : 32.f;
    std::vector<float> widths(items.size());
    float total = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        float w = std::max(normalLook.label(frame.cr, items[i]).x,
                           activeLook.label(frame.cr, items[i]).x);
        widths[i] = w + 2 * pad;
        total += widths[i] + (i ? gap : 0);
    }
    bool changed = false;
    for (int i = 0; i < int(items.size()); ++i) {
        if (v.click == id + "." + std::to_string(i)) {
            v.click.clear();
            v.dirty = true;
            if (selected != i) {
                selected = i;
                changed = true;
            }
        }
    }
    Options inner;
    inner.width = o.width.mode == Size::Mode::Fit ? Size::Fixed(total) : o.width;
    inner.height = Size::Fixed(height);
    frame.parent->children.push_back(Box(
        {.width = inner.width, .height = inner.height}, {total, height},
        [=, &selected, &v](Canvas c) {
            auto* cr = current->cr;
            ScopedPaint paint(cr, c);
            Rect box = bounds(c);
            std::vector<Rect> rects(items.size());
            float x = box.x;
            for (size_t i = 0; i < items.size(); ++i) {
                rects[i] = {x, box.y, widths[i], box.height};
                x += widths[i] + gap;
            }
            int index = std::clamp(selected, 0, int(items.size()) - 1);
            // Morph positions are stored relative to the control so moving the
            // whole control (e.g. a sidebar section expanding above it) does not
            // animate the indicator downwards; only changing the selected chip does.
            Rect target = rects[index];
            target.x -= box.x;
            target.y -= box.y;
            View::Morph& m = v.morphs["seg:" + id];
            m.seen = v.frame;
            if (!m.valid) {
                m.from = m.to = m.current = target;
                m.start = v.now;
                m.duration = 0;
                m.valid = true;
            } else if (m.to.x != target.x || m.to.y != target.y || m.to.width != target.width ||
                       m.to.height != target.height) {
                m.from = m.current;
                m.to = target;
                m.start = v.now;
                m.duration = 240;
            }
            if (m.duration > 0 && v.now < m.start + m.duration) {
                Easing ease;
                ease.kind = Easing::EaseOut;
                float t = ease(std::clamp(float((v.now - m.start) / m.duration), 0.f, 1.f));
                m.current = {m.from.x + (m.to.x - m.from.x) * t,
                             m.from.y + (m.to.y - m.from.y) * t,
                             m.from.width + (m.to.width - m.from.width) * t,
                             m.from.height + (m.to.height - m.from.height) * t};
                v.animating = true;
            } else {
                m.current = m.to;
                m.duration = 0;
            }
            Look indicator = style("SegmentIndicator", {});
            indicator.panel(cr, {box.x + m.current.x, box.y + m.current.y, m.current.width,
                                 m.current.height});
            for (int i = 0; i < int(items.size()); ++i) {
                std::string chipId = id + "." + std::to_string(i);
                bool active = i == selected;
                Look l = style(active ? "SegmentActive" : "Segment", {}, chipId);
                l = v.animatedLook(chipId, l);
                l.center = true;
                l.panel(cr, rects[i]);
                l.label(cr, items[i], rects[i]);
                v.targets.push_back({chipId, rects[i], true, clipUnit(c),
                                     o.cursor == Cursor::Auto ? Cursor::Pointer : o.cursor});
            }
        }));
    return changed;
}
App::App() : sheetData_(compileStyleSheet("")) {}
App::~App() {
    while (!windows_.empty())
        windows_.pop_back();
}
AppWindow App::createWindow(const char* title, WindowOptions o) {
    auto& v = *windows_.emplace_back(std::make_unique<View>(title, o));
    return {v.update, v.afterDraw, v.titleBar, v};
}
void App::setStyleSheet(std::string css) {
    sheetData_ = compileStyleSheet(std::move(css));
    for (auto& v : windows_)
        v->dirty = true;
}
void AppWindow::hide() {
    view.closed = true;
    SDL_HideWindow(nativeHandle());
}
void AppWindow::show() {
    view.closed = false;
    auto* handle = nativeHandle();
    const bool wasHidden = SDL_GetWindowFlags(handle) & SDL_WINDOW_HIDDEN;
    SDL_ShowWindow(handle);
    if (wasHidden && view.gpu) {
        // On Wayland a hidden window unmaps its surface and the compositor never
        // delivers the frame callback the Vulkan swapchain is waiting on, so the
        // next present blocks forever. A fresh swapchain on show avoids it.
        SDL_SetGPUSwapchainParameters(view.gpu->device(), handle,
                                      SDL_GPU_SWAPCHAINCOMPOSITION_SDR, view.presentMode);
    }
    requestRedraw();
}
void AppWindow::close() { view.closed = !view.allow || view.allow(); }
void AppWindow::setMenu(std::vector<Menu> m) { view.menus = std::move(m); }
void AppWindow::focus(std::string id) { view.setFocus(std::move(id)); }
void AppWindow::edit(SDL_Keycode key) {
    if (view.isEditor())
        view.editors[view.focus].events.push_back({key, SDL_KMOD_CTRL});
    view.dirty = true;
}
void AppWindow::onClose(std::function<bool()> allow) { view.allow = std::move(allow); }
Vec2 WindowSize() { return current->view.context.automatic().size; }
void AppWindow::forgetEditor(std::string_view id) {
    if (view.focus == id)
        view.setFocus({});
    view.editors.erase(std::string(id));
}
TabEvent TabBar(int active, const std::vector<Tab>& items, Tabs o) {
    if (o.visible < 1 || o.width < 48)
        throw std::invalid_argument("Invalid tab dimensions");
    auto& v = current->view;
    auto& [first, last] = v.tabs[o.id];
    const int count = int(items.size());
    if (active != last && active >= 0 && (active < first || active >= first + o.visible))
        first = std::max(0, active - o.visible + 1);
    last = active;
    first = std::clamp(first, 0, std::max(0, count - o.visible));
    TabEvent result;
    auto idOf = [&](int i) { return o.id + "." + items[i].id; };
    auto over = [](const std::string& h, const std::string& id) {
        return h == id || h == id + ".close";
    };
    int from = -1;
    for (int i = 0; i < count; ++i)
        if (v.drag == idOf(i))
            from = i;
    if (from >= 0 && v.drop.empty()) {
        int direction = v.hover == o.id + ".back" ? -1 : v.hover == o.id + ".next" ? 1 : 0;
        if (!direction)
            v.scrollAt = 0;
        else if (!v.scrollAt)
            v.scrollAt = SDL_GetTicks() + 350;
        else if (SDL_GetTicks() >= v.scrollAt) {
            first = std::clamp(first + direction, 0, std::max(0, count - o.visible));
            v.scrollAt = SDL_GetTicks() + 350;
        }
    }
    Row({.gap = 5}, [&] {
        if (first && Button("‹", {.id = o.id + ".back"}))
            --first;
        for (int i = first; i < std::min(first + o.visible, count); ++i) {
            auto id = idOf(i);
            const auto& item = items[i];
            bool hot = over(v.hover, id), moving = from >= 0 && from != i && hot;
            auto l = style("Button", {.className = i == active ? "tab" : "tabIdle", .id = id}, id);
            if (o.reorderable)
                v.draggable.insert(id);
            if (o.closable && (v.click == id + ".close" || over(v.middle, id)))
                result = {TabEvent::Close, i};
            else if (v.click == id)
                result = {TabEvent::Select, i};
            else if (from >= 0 && from != i && over(v.drop, id))
                result = {TabEvent::Move, from, i};
            current->parent->children.push_back(
                Box({Fixed(o.width), Fixed(38)}, {}, [=, &v](Canvas c) {
                    ScopedPaint paint(current->cr, c);
                    Rect r = bounds(c);
                    auto* cr = current->cr;
                    l.panel(cr, r);
                    v.targets.push_back({id, r, false, clipUnit(c), Cursor::Pointer});
                    float right = r.x + r.width;
                    auto text = l;
                    text.center = false;
                    text.label(cr, item.label,
                               {r.x + 10, r.y, r.width - (o.closable || item.modified ? 39 : 20),
                                r.height});
                    Effects::get(cr)->ink.push_back(r);
                    Rect button{right - 27, r.y + 7, 24, 24};
                    if (o.closable)
                        v.targets.push_back(
                            {id + ".close", button, false, clipUnit(c), Cursor::Pointer});
                    if (item.modified && (!hot || !o.closable)) {
                        source(cr, l.ink);
                        cairo_arc(cr, right - 15, r.y + 19, 3.5, 0, 2 * G_PI);
                        cairo_fill(cr);
                    } else if (o.closable && (hot || i == active)) {
                        if (v.hover == id + ".close") {
                            Look bg;
                            bg.apply("background:#858da836;border-radius:7");
                            bg.panel(cr, button);
                        }
                        source(cr, l.ink);
                        cairo_set_line_width(cr, 1.5);
                        for (int sign : {-1, 1}) {
                            cairo_move_to(cr, right - 19, r.y + 19 - 4 * sign);
                            cairo_line_to(cr, right - 11, r.y + 19 + 4 * sign);
                        }
                        cairo_stroke(cr);
                    }
                    if (moving && v.drop.empty()) {
                        source(cr, {96, 112, 232});
                        cairo_rectangle(cr, (i > from ? right + 1 : r.x - 4), r.y, 3, r.height);
                        cairo_fill(cr);
                    }
                }));
        }
        if (first + o.visible < count && Button("›", {.id = o.id + ".next"}))
            ++first;
    });
    if (from >= 0 && (v.drop == o.id + ".next" || v.drop == o.id + ".back")) {
        int destination =
            v.drop == o.id + ".back" ? first : std::min(first + o.visible - 1, count - 1);
        if (destination != from)
            result = {TabEvent::Move, from, destination};
    }
    if (result.kind != TabEvent::None)
        v.dirty = true;
    return result;
}
bool TabBar(int& active, const std::vector<std::string>& labels, Tabs o) {
    if (o.visible < 1)
        throw std::invalid_argument("TabBar needs at least one visible tab");
    auto& [first, last] = current->view.tabs[o.id];
    if (active != last && active >= 0 && (active < first || active >= first + o.visible))
        first = std::max(0, active - o.visible + 1);
    last = active;
    int count = int(labels.size());
    first = std::clamp(first, 0, std::max(0, count - o.visible));
    bool changed = false;
    Row({.gap = 5}, [&] {
        if (first && Button("‹", {.id = o.id + ".back"}))
            --first;
        for (int i = first; i < std::min(first + o.visible, count); ++i) {
            if (Button(labels[i], {.width = Fixed(o.width),
                                   .className = i == active ? "tab" : "",
                                   .id = o.id + std::to_string(i)})) {
                active = i;
                changed = true;
            }
        }
        if (first + o.visible < count && Button("›", {.id = o.id + ".next"}))
            ++first;
    });
    return changed;
}
void Sidebar(Options o, Content f) {
    o.height = Fill();
    Column(o, f);
}
void StatusBar(Content f) { Row({.width = Fill(), .padding = 4, .gap = 20}, f); }
namespace {
void updateScroll(Scroll& s, float contentHeight, float boxHeight) {
    float maxOffset = std::max(0.f, contentHeight - boxHeight);
    if (s.stick && s.atEnd && !s.wheeled)
        s.offset = maxOffset;
    s.offset = std::clamp(s.offset, 0.f, maxOffset);
    s.atEnd = s.offset >= maxOffset - 0.5f;
    s.wheeled = false;
    s.viewport = boxHeight;
    s.content = contentHeight;
}
void paintScrollbar(cairo_t* cr, const Canvas& c, Rect box, float contentHeight, float offset,
                    float maxOffset) {
    if (contentHeight <= box.height)
        return;
    ScopedPaint paint(cr, c);
    float barWidth = 6;
    float x = box.x + box.width - barWidth - 3;
    float thumb = std::min(box.height, std::max(24.f, box.height * box.height / contentHeight));
    float y = box.y + (box.height - thumb) * (maxOffset > 0 ? offset / maxOffset : 0);
    Look bar;
    bar.apply("background:#8f98b366;border-radius:3");
    bar.panel(cr, {x, y, barWidth, thumb});
}
std::shared_ptr<Layout> buildRow(const std::function<void(int)>& item, int index) {
    auto row = std::make_shared<Layout>(
        gui::Column(Style{.width = Size::Fill(), .height = Size::Fit()}, {}));
    auto* parent = std::exchange(current->parent, row.get());
    item(index);
    current->parent = parent;
    return row;
}
} // namespace
void ScrollView(Scroll& state, Options o, Content f) {
    auto& v = current->view;
    // A scroll area needs a bounded extent; Fit defaults to filling it.
    if (o.width.mode == Size::Mode::Fit)
        o.width = Fill();
    if (o.height.mode == Size::Mode::Fit)
        o.height = Fill();
    Layout content =
        gui::Column(Style{.width = Fill(), .height = Fit(), .padding = o.padding, .gap = o.gap}, {});
    auto* parent = std::exchange(current->parent, &content);
    f();
    current->parent = parent;
    auto body = std::make_shared<Layout>(std::move(content));
    std::string id = o.id.empty() ? "scroll" : o.id;
    Look frameStyle = style("ScrollView", o, id);
    current->parent->children.push_back(Box(
        {o.width, o.height}, {0, 0}, [=, &state, &v](Canvas c) {
            auto* cr = current->cr;
            {
                ScopedPaint paint(cr, c);
                frameStyle.panel(cr, bounds(c));
            }
            Rect box = bounds(c);
            if (box.width <= 0 || box.height <= 0)
                return;
            Vec2 measured = c.measure(*body, box.width);
            float contentHeight = measured.y;
            updateScroll(state, contentHeight, box.height);
            float maxOffset = std::max(0.f, contentHeight - box.height);
            v.scrolls.push_back({box, &state});
            Rect pixels{c.origin.x, c.origin.y, c.size.x * c.scale, c.size.y * c.scale};
            Canvas view = c;
            view.origin.y -= state.offset * c.scale;
            view.size = {box.width, contentHeight};
            view.clip = intersectClip(c.clip, pixels);
            if (view.clip.width > 0 && view.clip.height > 0)
                view.layout(std::move(*body));
            paintScrollbar(cr, c, box, contentHeight, state.offset, maxOffset);
        }));
}
void ListView(Scroll& state, int count, std::function<void(int)> item, Options o) {
    auto& v = current->view;
    if (o.width.mode == Size::Mode::Fit)
        o.width = Fill();
    if (o.height.mode == Size::Mode::Fit)
        o.height = Fill();
    std::string id = o.id.empty() ? "list" : o.id;
    Look frameStyle = style("ScrollView", o, id);
    auto fn = std::make_shared<std::function<void(int)>>(std::move(item));
    current->parent->children.push_back(Box(
        {o.width, o.height}, {0, 0}, [=, &state, &v](Canvas c) {
            auto* cr = current->cr;
            {
                ScopedPaint paint(cr, c);
                frameStyle.panel(cr, bounds(c));
            }
            Rect box = bounds(c);
            if (box.width <= 0 || box.height <= 0)
                return;
            float gap = o.gap, pad = o.padding;
            float width = std::max(0.f, box.width - 2 * pad);
            if (state.heightWidth != width)
                state.heights.assign(count, std::numeric_limits<float>::quiet_NaN());
            else
                state.heights.resize(count, std::numeric_limits<float>::quiet_NaN());
            state.heightWidth = width;
            // Row positions. Rows not measured before are built once and measured.
            std::vector<float> positions(count);
            float y = pad;
            for (int i = 0; i < count; ++i) {
                positions[i] = y;
                if (std::isnan(state.heights[i])) {
                    auto row = buildRow(*fn, i);
                    state.heights[i] = c.measure(*row, width).y;
                }
                y += state.heights[i] + gap;
            }
            float contentHeight = count ? y - gap + pad : 2 * pad;
            updateScroll(state, contentHeight, box.height);
            float maxOffset = std::max(0.f, contentHeight - box.height);
            v.scrolls.push_back({box, &state});
            float top = state.offset, bottom = top + box.height;
            int first = 0;
            while (first < count && positions[first] + state.heights[first] < top)
                ++first;
            int last = first;
            while (last < count && positions[last] < bottom)
                ++last;
            Layout content = gui::Column(Style{.width = Fill(), .height = Fit()}, {});
            if (first < last) {
                float lead = std::max(0.f, positions[first] - state.offset);
                if (lead > 0)
                    content.children.push_back(
                        Box({.width = Fill(), .height = Fixed(lead)}, {}));
                for (int i = first; i < last; ++i) {
                    content.children.push_back(std::move(*buildRow(*fn, i)));
                    if (gap > 0 && i + 1 < last)
                        content.children.push_back(
                            Box({.width = Fill(), .height = Fixed(gap)}, {}));
                }
                float end = positions[last - 1] + state.heights[last - 1] + gap;
                if (end < contentHeight)
                    content.children.push_back(
                        Box({.width = Fill(), .height = Fixed(contentHeight - end)}, {}));
            }
            Rect pixels{c.origin.x, c.origin.y, c.size.x * c.scale, c.size.y * c.scale};
            Canvas view = c;
            view.origin.x += pad * c.scale;
            view.size = {width, contentHeight};
            view.clip = intersectClip(c.clip, pixels);
            if (view.clip.width > 0 && view.clip.height > 0)
                view.layout(std::move(content));
            paintScrollbar(cr, c, box, contentHeight, state.offset, maxOffset);
        }));
}
void Tree(std::string name, bool& expanded, Content f) {
    if (Button((expanded ? "⌄  " : "›  ") + name, {.width = Fill(),
                                                   .height = Fixed(26),
                                                   .className = "treeHeader",
                                                   .css = "text-align:left",
                                                   .id = "tree." + name}))
        expanded = !expanded;
    if (expanded)
        f();
}
bool TreeItem(std::string name, bool selected, std::string id) {
    return Button("◇   " + name, {.width = Fill(),
                                  .className = selected ? "selected" : "treeItem",
                                  .css = "text-align:left",
                                  .id = id});
}
void MenuButton() {
    auto& v = current->view;
    if (Button("☰", {.id = "menu.toggle"})) {
        v.menu = !v.menu;
        v.menuCursor.clear();
        if (v.menu)
            v.menuOpened = v.now;
    }
    auto& node = current->parent->children.back();
    node.paint = [draw = node.paint, &v](Canvas c) {
        draw(c);
        auto r = bounds(c);
        v.popup = {r.x, r.y + r.height + 6};
    };
}
namespace {
bool field(std::string& text, std::string hint, Options o, bool multi, EditorOptions props) {
    auto& v = current->view;
    std::string id = multi ? props.id : (o.id.empty() ? "search" : o.id);
    auto& ed = v.editors[id];
    ed.multiline = multi;
    ed.submitOnEnter = props.submitOnEnter;
    ed.tabIndent = props.tabIndent;
    // Fields are addressed by their computed id, so #id rules (including
    // :focus) style TextEditor and SearchBox too.
    Options styled = o;
    styled.id = id;
    Look l = style(multi ? "TextEditor" : "SearchBox", styled, id);
    l = v.animatedLook(id, l);
    if (multi && props.fontSize > 0)
        l.font = props.fontSize;
    current->parent->children.push_back(Box({multi ? Fill() : o.width, multi ? Fill() : o.height},
                                            {170, 38}, [=, &text, &ed, &v](Canvas c) {
                                                ScopedPaint paint(current->cr, c);
                                                auto r = bounds(c);
                                                v.targets.push_back(
                                                    {id, r, true, clipUnit(c),
                                                     multi ? props.cursor
                                                           : (o.cursor == Cursor::Auto
                                                                  ? Cursor::Text
                                                                  : o.cursor)});
                                                if (!ed.events.empty())
                                                    v.dirty = true;
                                                ed.paint(current->cr, r, l, text,
                                                         multi ? props.placeholder : hint,
                                                         v.focus == id, multi, props.wordWrap,
                                                         multi && props.lineNumbers, v.now,
                                                         v.windowActive, v.wakeAt);
                                            }));
    bool submitted = v.submit == id;
    if (submitted)
        v.submit.clear();
    return submitted;
}
} // namespace
bool TextEditor(std::string& text, EditorOptions o) { return field(text, "", {}, true, o); }
bool SearchBox(std::string hint, std::string& text, Options o) {
    return field(text, std::move(hint), std::move(o), false, {});
}

void AppWindow::requestRedraw() { view.dirty = true; }
void AppWindow::post(std::function<void()> fn) { view.post(std::move(fn)); }
SDL_Window* AppWindow::nativeHandle() const { return view.window.nativeHandle(); }
int App::run() {
    while (true) {
        bool pending = false, open = false;
        for (size_t i = 0; i < windows_.size(); ++i) {
            auto& v = *windows_[i];
            if (v.owner && (SDL_GetWindowFlags(v.owner) & SDL_WINDOW_HIDDEN))
                v.closed = true;
            if (v.closed) {
                if (!(SDL_GetWindowFlags(v.window.nativeHandle()) & SDL_WINDOW_HIDDEN))
                    SDL_HideWindow(v.window.nativeHandle());
                continue;
            }
            if (v.runPosted())
                v.dirty = true;
            if (v.closed)
                continue;
            open = true;
            if (v.dirty) {
                // Keep the sheet alive even if a callback calls app.setStyleSheet() mid-frame.
                auto sheet = sheetData_;
                render(v, sheet.get());
            }
            pending |= v.dirty || v.closed;
        }
        if (!open)
            return 0;
        SDL_Event e;
        if (!pending) {
            double nowMs = double(SDL_GetTicksNS()) / 1e6;
            int timeout = 500;
            bool hasWake = false;
            for (auto& v : windows_) {
                if (v->closed || v->wakeAt <= 0)
                    continue;
                int remaining = std::max(1, int(std::ceil(v->wakeAt - nowMs)));
                timeout = hasWake ? std::min(timeout, remaining) : remaining;
                hasWake = true;
            }
            if (!SDL_WaitEventTimeout(nullptr, timeout)) {
                double t = double(SDL_GetTicksNS()) / 1e6;
                bool wakeDue = false;
                for (auto& v : windows_) {
                    if (!v->closed && v->wakeAt > 0 && t + 0.5 >= v->wakeAt) {
                        v->dirty = true;
                        wakeDue = true;
                    }
                }
                if (!wakeDue)
                    for (auto& v : windows_)
                        v->dirty = true;
                continue;
            }
        }
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) {
                for (auto& v : windows_)
                    if (!v->closed)
                        v->closed = !v->allow || v->allow();
                break;
            }
            for (auto& v : windows_)
                if (!v->closed && SDL_GetWindowFromEvent(&e) == v->window.nativeHandle())
                    v->event(e);
            if (e.type == SDL_EVENT_MOUSE_BUTTON_UP || e.type == SDL_EVENT_TEXT_INPUT ||
                e.type == SDL_EVENT_KEY_DOWN)
                break;
        }
    }
}
} // namespace gui

namespace gui {
std::optional<Rect> AppWindow::bounds(std::string_view id) const {
    for (auto& target : view.targets)
        if (target.id == id || target.id.starts_with(std::string(id) + "##"))
            return target.bounds;
    return {};
}
void AppWindow::saveFrame(const std::string& path) const {
    if (current && &current->view == &view) {
#ifdef GUI_OPENGL
        if (view.gl)
            view.compositor().capture(cairo_get_target(current->cr));
        else
#endif
            view.gpu->compositor().capture(cairo_get_target(current->cr));
    }
    if (!current || &current->view != &view ||
        cairo_surface_write_to_png(cairo_get_target(current->cr), path.c_str()) !=
            CAIRO_STATUS_SUCCESS)
        throw std::runtime_error("Could not capture UI frame");
}
} // namespace gui

namespace gui {
SDL_GPUDevice* AppWindow::gpuDevice() const { return view.gpu ? view.gpu->device() : nullptr; }
SDL_GPUDevice* CurrentDevice() {
    auto& gpu = current->view.gpu;
    return gpu ? gpu->device() : nullptr;
}
namespace {
void imageCommand(Canvas c, SDL_GPUTexture* texture, ViewportOptions options,
                  Uint32 glTexture = 0) {
    auto* effects = Effects::get(current->cr);
    auto& cmd = effects->commands.emplace_back();
    cmd.kind = EffectCommand::Texture;
    cmd.texture = texture;
    cmd.glTexture = glTexture;
    cmd.flip = options.flipY;
    cmd.rect = {c.origin.x, c.origin.y, c.size.x * c.scale, c.size.y * c.scale};
    cmd.clip = c.clip;
    if (options.continuous)
        current->view.dirty = true;
}
} // namespace

void Image(SDL_GPUTexture* texture, ViewportOptions options) {
    if (!texture || !CurrentDevice())
        throw std::invalid_argument("Image requires an SDL GPU texture");
    current->parent->children.push_back(Box({options.width, options.height}, {}, [=](Canvas c) {
        if (c.size.x > 0 && c.size.y > 0)
            imageCommand(c, texture, options);
    }));
}

void Viewport(std::string id, std::function<void(const Framebuffer&)> draw,
              ViewportOptions options) {
    current->parent->children.push_back(Box({options.width, options.height}, {}, [=](Canvas c) {
        auto& v = current->view;
        if (c.size.x <= 0 || c.size.y <= 0)
            return;
        if (!v.activeViewports.insert(id).second)
            throw std::invalid_argument("Duplicate viewport ID: " + id);
        auto& buffer = v.viewports[id];
        Uint32 w = std::max(1l, std::lround(c.size.x * c.scale)),
               h = std::max(1l, std::lround(c.size.y * c.scale));
#ifdef GUI_OPENGL
        if (v.gl) {
            buffer.frame.glTexture = v.compositor().viewport(id, w, h);
            buffer.frame.width = w;
            buffer.frame.height = h;
        } else
#endif
            buffer.resize(v.gpu->device(), w, h);
        buffer.frame.input = c.input;
        buffer.frame.input.pressed = v.justPressed == id;
        buffer.frame.input.released = v.justReleased == id;
        buffer.frame.input.down = v.pressed == id;
        buffer.frame.input.mouse = {c.input.mouse.x * c.scale, c.input.mouse.y * c.scale};
        buffer.frame.hovered = c.input.mouse.x >= 0 && c.input.mouse.y >= 0 &&
                               c.input.mouse.x < c.size.x && c.input.mouse.y < c.size.y;
        v.targets.push_back({id, bounds(c), false, clipUnit(c), Cursor::Default});
        draw(buffer.frame);
        imageCommand(c, buffer.frame.texture, options, buffer.frame.glTexture);
    }));
}
} // namespace gui

namespace gui::detail {
DockInput dockInput() {
    auto& v = current->view;
    return {v.pointer, v.drag, !v.drop.empty()};
}
void dockHandle(const std::string& id) { current->view.draggable.insert(id); }
void preview(Rect r) { current->view.preview = r; }
void region(std::function<void(Rect)> fn) {
    auto& paint = current->parent->paint;
    paint = [draw = std::move(paint), fn = std::move(fn)](Canvas c) {
        if (draw)
            draw(c);
        fn(bounds(c));
    };
}
} // namespace gui::detail
