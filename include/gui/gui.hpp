#pragma once
#include <gui/Viewport.hpp>
#include <gui/Docking.hpp>
#include <gui/Gui.h>
#include <format>
#include <string>
#include <optional>
#include <string_view>

namespace gui {
enum class Theme { Light, Dark, Glass, Soft, Brutalist };
std::string_view StyleSheet(Theme theme);
enum class DecorationMode { Automatic, ServerSideDecorations, ClientSideDecorations, Borderless };
struct WindowOptions {
    int width = 640, height = 480, minWidth = 280, minHeight = 200;
    bool resizable = true;
    DecorationMode decorations = DecorationMode::Automatic;
    SDL_Window* utilityParent = nullptr;
    OpenGLSurface* openGL = nullptr;
};
struct Options {
    Size width = Size::Fit(), height = Size::Fit();
    float padding = 0, gap = 0;
    std::string className, css, id;
    // Buttons join the Tab order unless this is false.
    bool focusable = true;
};
struct Update {
    std::vector<std::function<void()>> callbacks;
    void operator+=(std::function<void()> fn) { callbacks.push_back(std::move(fn)); }
};
struct Action {
    std::string label;
    SDL_Keycode shortcut{};
    std::function<void()> invoke;
};
struct Menu {
    std::string name;
    std::vector<Action> actions;
};
struct View;
struct AppWindow {
    Update& update;
    Update& afterDraw;
    Update& titleBar;
    void setMenu(std::vector<Menu> menus);
    void focus(std::string id);
    void edit(SDL_Keycode key);
    void forgetEditor(std::string_view id);
    void onClose(std::function<bool()> allow);
    std::optional<Rect> bounds(std::string_view id) const;
    void saveFrame(const std::string& path) const;
    View& view;
    void close();
    void hide();
    void show();
    void requestRedraw();
    SDL_Window* nativeHandle() const;
    SDL_GPUDevice* gpuDevice() const;
};
class App {
    Application platform_;
    std::vector<std::unique_ptr<View>> windows_;
    std::string sheet_;

  public:
    App();
    ~App();
    AppWindow createWindow(const char* title, WindowOptions options = {});
    void setStyleSheet(std::string css);
    void setTheme(Theme theme) { setStyleSheet(std::string(StyleSheet(theme))); }
    int run();
};
using Content = std::function<void()>;
struct EditorOptions {
    std::string id = "editor";
    bool wordWrap = true, lineNumbers = true;
    float fontSize = 0;
    // Return submits instead of inserting a newline. Shift+Return inserts one.
    bool submitOnEnter = false;
    // Tab indents instead of moving focus. Ctrl+Tab still leaves the editor.
    bool tabIndent = false;
};
// Both return true on the frame after Enter submits the field.
bool TextEditor(std::string& text, EditorOptions options = {});
bool SearchBox(std::string hint, std::string& text, Options options = {});
void MenuButton();
struct Tabs {
    std::string id = "tab";
    int visible = 3;
    float width = 126;
    bool closable = true, reorderable = true;
};
struct Tab {
    std::string id, label;
    bool modified = false;
};
struct TabEvent {
    enum Kind { None, Select, Close, Move } kind = None;
    int index = -1, destination = -1;
};
TabEvent TabBar(int active, const std::vector<Tab>& tabs, Tabs options = {});
bool TabBar(int& active, const std::vector<std::string>& labels, Tabs options = {});
void Sidebar(Options options, Content children);
void StatusBar(Content children);
void Tree(std::string name, bool& expanded, Content children);
bool TreeItem(std::string name, bool selected, std::string id);
Vec2 WindowSize();
void Center(Content);
void Row(Options, Content);
void Column(Options, Content);
inline void Row(Content f) { Row(Options{}, std::move(f)); }
inline void Column(Content f) { Column(Options{}, std::move(f)); }
void Spacer();
void Heading(std::string text, Options options = {});
void Text(std::string text, Options options = {});
template <typename... Args>
    requires(sizeof...(Args) > 0)
void Text(std::format_string<Args...> fmt, Args&&... args) {
    Text(std::format(fmt, std::forward<Args>(args)...));
}
bool Button(std::string label, Options options = {});
constexpr Size Fill() { return Size::Fill(); }
constexpr Size Fixed(float value) { return Size::Fixed(value); }
constexpr Size Fit() { return Size::Fit(); }
} // namespace gui
