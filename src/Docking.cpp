#include <glib.h>
#include <sstream>
#include <utility>
#include "DockInput.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <map>
#include <set>
#include <stdexcept>
#include <SDL3/SDL.h>

namespace gui {
namespace {
struct Node {
    std::vector<std::string> tabs;
    std::string active;
    std::vector<Node> children;
    bool horizontal = true;
    float ratio = .5f;
    bool leaf() const { return children.empty(); }
    bool empty() const { return leaf() && tabs.empty(); }
    Node* find(const std::string& id) {
        if (leaf())
            return std::ranges::find(tabs, id) != tabs.end() ? this : nullptr;
        if (auto* n = children[0].find(id))
            return n;
        return children[1].find(id);
    }
    Node& first() { return leaf() ? *this : children.front().first(); }
    void remove(const std::string& id) {
        if (leaf()) {
            std::erase(tabs, id);
            if (active == id)
                active = tabs.empty() ? "" : tabs.front();
            return;
        }
        for (int i = 0; i < 2; i++) {
            children[i].remove(id);
            if (children[i].empty()) {
                Node remaining = std::move(children[1 - i]);
                *this = std::move(remaining);
                return;
            }
        }
    }
    void write(std::ostream& out) const {
        if (leaf()) {
            out << "group " << tabs.size() << " " << std::quoted(active);
            for (auto& id : tabs)
                out << " " << std::quoted(id);
            out << "\n";
        } else {
            out << (horizontal ? "row " : "column ") << ratio << "\n";
            for (auto& child : children)
                child.write(out);
        }
    }
};
struct Tool {
    int width = 640, height = 420, x = SDL_WINDOWPOS_UNDEFINED, y = SDL_WINDOWPOS_UNDEFINED;
};
struct Panel {
    std::string title;
    Content draw;
};
bool contains(Rect r, Vec2 p) {
    return p.x >= r.x && p.y >= r.y && p.x < r.x + r.width && p.y < r.y + r.height;
}
void require(bool valid) {
    if (!valid)
        throw std::runtime_error("Invalid docking layout");
}
Node readNode(std::istream& in, std::set<std::string>& unused, int depth = 0) {
    Node n;
    std::string kind;
    require(depth <= 64 && bool(in >> kind));
    if (kind == "group") {
        size_t count;
        require(bool(in >> count >> std::quoted(n.active)) && count <= unused.size() &&
                (count || !depth));
        while (count--) {
            std::string id;
            require(bool(in >> std::quoted(id)) && unused.erase(id) == 1);
            n.tabs.push_back(id);
        }
        require(n.empty() ? n.active.empty() : n.find(n.active) != nullptr);
    } else {
        require((kind == "row" || kind == "column") && bool(in >> n.ratio) && n.ratio >= .1f &&
                n.ratio <= .9f);
        n.horizontal = kind == "row";
        for (int i = 0; i < 2; i++)
            n.children.push_back(readNode(in, unused, depth + 1));
    }
    return n;
}
} // namespace
struct DockSpace::State : std::enable_shared_from_this<State> {
    App& app;
    AppWindow host;
    Node root;
    std::map<std::string, Panel> panels;
    std::map<std::string, AppWindow> windows;
    std::map<std::string, Tool> floating;
    std::map<std::string, Rect> bounds;
    std::set<std::string> returning;
    State(App& app, AppWindow host) : app(app), host(host) {}
    ~State() {
        for (auto& [id, w] : windows)
            w.hide();
    }
    void place(const std::string& id, const std::string& relative, DockSide side, float fraction) {
        if (!panels.contains(id) || (!relative.empty() && !root.find(relative)) ||
            !std::isfinite(fraction) || fraction < .1f || fraction > .9f)
            throw std::invalid_argument("Unknown panel or invalid split");
        if (id == relative)
            return;
        if (floating.erase(id))
            windows.at(id).hide();
        root.remove(id);
        auto* target = relative.empty() ? &root.first() : root.find(relative);
        if (target->empty() || side == DockSide::Tab) {
            target->tabs.push_back(id);
            target->active = id;
        } else {
            Node old = std::move(*target), fresh;
            fresh.tabs = {id};
            fresh.active = id;
            *target = Node{};
            target->horizontal = side == DockSide::Left || side == DockSide::Right;
            bool before = side == DockSide::Left || side == DockSide::Top;
            target->ratio = before ? fraction : 1 - fraction;
            target->children.push_back(before ? std::move(fresh) : std::move(old));
            target->children.push_back(before ? std::move(old) : std::move(fresh));
        }
        host.requestRedraw();
    }
    void pop(const std::string& id, Tool geometry) {
        auto& p = panels.at(id);
        bool reuse = windows.contains(id);
        if (!reuse) {
            auto child = app.createWindow(p.title.c_str(), {.width = geometry.width,
                                                            .height = geometry.height,
                                                            .minWidth = 160,
                                                            .minHeight = 120,
                                                            .utilityParent = host.nativeHandle()});
            auto weak = weak_from_this();
            auto back = [weak, id] {
                if (auto s = weak.lock()) {
                    s->returning.insert(id);
                    s->host.requestRedraw();
                }
                return true;
            };
            child.onClose(back);
            child.update += [weak, id, back] {
                auto s = weak.lock();
                if (!s)
                    return;
                Row({.width = Fill(), .padding = 5, .gap = 8}, [&] {
                    Heading(s->panels.at(id).title,
                            {.width = Fill(), .height = Fixed(36), .css = "font-size:16"});
                    if (Button("Dock", {.id = "dock.return"}))
                        back();
                });
                s->panels.at(id).draw();
            };
            windows.emplace(id, child);
        }
        auto child = windows.at(id);
        auto* handle = child.nativeHandle();
        if (reuse) {
            auto factor = SDL_GetWindowDisplayScale(handle) / SDL_GetWindowPixelDensity(handle);
            SDL_SetWindowSize(handle, std::lround(geometry.width * factor),
                              std::lround(geometry.height * factor));
            child.show();
        }
        if (!SDL_WINDOWPOS_ISUNDEFINED(geometry.x))
            SDL_SetWindowPosition(handle, geometry.x, geometry.y);
        floating[id] = geometry;
        root.remove(id);
        host.requestRedraw();
    }
    void drop(Node& n, const std::string& path, const std::string& id, detail::DockInput input,
              bool& found) {
        if (!n.leaf()) {
            for (int i = 0; i < 2 && !found; ++i)
                drop(n.children[i], path + char('0' + i), id, input, found);
            return;
        }
        auto r = bounds[path];
        if (!contains(r, input.point))
            return;
        found = true;
        float x = (input.point.x - r.x) / r.width, y = (input.point.y - r.y) / r.height;
        DockSide side = DockSide::Tab;
        if (x < .23) {
            side = DockSide::Left;
            r.width *= .5;
        } else if (x > .77) {
            side = DockSide::Right;
            r.width *= .5;
            r.x += r.width;
        } else if (y < .23) {
            side = DockSide::Top;
            r.height *= .5;
        } else if (y > .77) {
            side = DockSide::Bottom;
            r.height *= .5;
            r.y += r.height;
        }
        auto relative = n.active;
        if (relative == id && n.tabs.size() > 1)
            relative = n.tabs[0] == id ? n.tabs[1] : n.tabs[0];
        if (!input.released)
            detail::preview(r);
        else if (id != relative)
            place(id, relative, side, .5);
    }
    void draw(Node& n, std::string path, Options area) {
        auto input = detail::dockInput();
        auto content = [&] {
            detail::region([this, path](Rect r) { bounds[path] = r; });
            if (!n.leaf()) {
                auto splitter = "split." + path;
                Rect r = bounds[path];
                if (input.dragged == splitter && r.width > 0 && r.height > 0)
                    n.ratio = std::clamp(n.horizontal ? (input.point.x - r.x) / r.width
                                                      : (input.point.y - r.y) / r.height,
                                         .1f, .9f);
                auto portion = [&](float f) {
                    return Options{.width = n.horizontal ? Size::Weighted(f) : Fill(),
                                   .height = n.horizontal ? Fill() : Size::Weighted(f)};
                };
                draw(n.children[0], path + "0", portion(n.ratio));
                Button("", {.width = n.horizontal ? Fixed(6) : Fill(),
                            .height = n.horizontal ? Fill() : Fixed(6),
                            .css = "background:#dfe2ea;border-radius:1",
                            .id = splitter,
                            .focusable = false,
                            .cursor = n.horizontal ? Cursor::ResizeHorizontal
                                                   : Cursor::ResizeVertical});
                detail::dockHandle(splitter);
                draw(n.children[1], path + "1", portion(1 - n.ratio));
                return;
            }
            if (n.empty()) {
                Center([] { Text("Drop a panel here"); });
                return;
            }
            Row({.width = Fill(), .gap = 2}, [&] {
                for (auto& id : n.tabs) {
                    std::string key = "dock." + id;
                    if (Button(panels.at(id).title, {.width = Fill(),
                                                     .height = Fixed(34),
                                                     .className = n.active == id ? "tab" : "",
                                                     .id = key}))
                        n.active = id;
                    detail::dockHandle(key);
                }
                if (Button("↗",
                           {.width = Fixed(34), .height = Fixed(34), .id = "float." + n.active}))
                    detachNext = n.active;
            });
            Column({.width = Fill(), .height = Fill(), .padding = 6}, panels.at(n.active).draw);
        };
        if (!n.leaf() && n.horizontal)
            Row(area, content);
        else
            Column(area, content);
    }
    std::string detachNext;
};

DockSpace::DockSpace(App& app, AppWindow host) : state_(std::make_shared<State>(app, host)) {}
void DockSpace::add(std::string id, std::string title, Content draw) {
    auto& s = *state_;
    if (id.empty() || !draw || !s.panels.emplace(id, Panel{title, draw}).second)
        throw std::invalid_argument("Expected a unique panel ID and callback");
    s.place(id, "", DockSide::Tab, .5);
}
void DockSpace::dock(const std::string& id, const std::string& target, DockSide side,
                     float fraction) {
    state_->place(id, target, side, fraction);
}
void DockSpace::detach(const std::string& id, int w, int h) {
    if (w < 160 || h < 120)
        throw std::invalid_argument("Panel too small");
    state_->pop(id, {w, h});
}
SDL_Window* DockSpace::detachedWindow(const std::string& id) const {
    return state_->floating.contains(id) ? state_->windows.at(id).nativeHandle() : nullptr;
}
void DockSpace::show() {
    auto& s = *state_;
    for (const auto& id : std::exchange(s.returning, {}))
        if (s.floating.contains(id))
            dock(id);
    if (!s.detachNext.empty())
        detach(std::exchange(s.detachNext, {}));
    auto input = detail::dockInput();
    if (input.dragged.starts_with("dock.")) {
        auto id = input.dragged.substr(5);
        bool found = false;
        if (s.panels.contains(id)) {
            s.drop(s.root, "root", id, input, found);
            if (!found && input.released)
                detach(id);
        }
    }
    s.draw(s.root, "root", {.width = Fill(), .height = Fill()});
}
void DockSpace::save(const std::filesystem::path& file) const {
    auto& s = *state_;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << "GUI-Dock 1\n" << std::setprecision(9);
    s.root.write(out);
    out << s.floating.size() << "\n";
    for (auto [id, t] : s.floating) {
        auto* handle = s.windows.at(id).nativeHandle();
        SDL_GetWindowSizeInPixels(handle, &t.width, &t.height);
        float scale = SDL_GetWindowDisplayScale(handle);
        if (scale <= 0)
            throw std::runtime_error(SDL_GetError());
        t.width = std::max(160, int(std::lround(t.width / scale)));
        t.height = std::max(120, int(std::lround(t.height / scale)));
        if (std::string_view(SDL_GetCurrentVideoDriver()) != "wayland")
            SDL_GetWindowPosition(handle, &t.x, &t.y);
        out << std::quoted(id) << " " << t.width << " " << t.height << " " << t.x << " " << t.y
            << "\n";
    }
    auto path = file.u8string();
    auto data = out.str();
    if (!g_file_set_contents(reinterpret_cast<const char*>(path.c_str()), data.data(), data.size(),
                             nullptr))
        throw std::runtime_error("Cannot write dock layout");
}
void DockSpace::load(const std::filesystem::path& file) {
    auto& s = *state_;
    std::ifstream in(file);
    in.imbue(std::locale::classic());
    std::string magic;
    int version;
    require(bool(in >> magic >> version) && magic == "GUI-Dock" && version == 1);
    std::set<std::string> unused;
    for (auto& [id, p] : s.panels)
        unused.insert(id);
    auto tree = readNode(in, unused);
    size_t count;
    require(bool(in >> count) && count == unused.size());
    std::map<std::string, Tool> tools;
    while (count--) {
        std::string id;
        Tool t;
        require(bool(in >> std::quoted(id) >> t.width >> t.height >> t.x >> t.y) &&
                unused.erase(id) == 1 && t.width >= 160 && t.width <= 16384 && t.height >= 120 &&
                t.height <= 16384);
        tools.emplace(id, t);
    }
    require((in >> std::ws).eof());
    s.returning.clear();
    s.detachNext.clear();
    for (auto& [id, w] : s.windows)
        if (!tools.contains(id))
            w.hide();
    s.floating.clear();
    s.root = std::move(tree);
    for (auto& [id, t] : tools)
        s.pop(id, t);
    s.host.requestRedraw();
}
} // namespace gui
