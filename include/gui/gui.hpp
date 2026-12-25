#pragma once
#include <gui/Viewport.hpp>
#include <gui/Docking.hpp>
#include <gui/Gui.h>
#include <format>
#include <limits>
#include <memory>
#include <string>
#include <optional>
#include <string_view>

namespace gui {
enum class Theme { Light, Dark, Glass, Soft, Brutalist };
std::string_view StyleSheet(Theme theme);
enum class DecorationMode { Automatic, ServerSideDecorations, ClientSideDecorations, Borderless };
// Swapchain presentation. Vsync syncs frames to the display refresh rate;
// Mailbox replaces the pending frame without tearing for lower latency;
// Immediate presents as fast as frames are drawn and may tear.
enum class PresentMode { Vsync, Mailbox, Immediate };
struct WindowOptions {
    int width = 640, height = 480, minWidth = 280, minHeight = 200;
    bool resizable = true;
    DecorationMode decorations = DecorationMode::Automatic;
    SDL_Window* utilityParent = nullptr;
    OpenGLSurface* openGL = nullptr;
    PresentMode presentMode = PresentMode::Vsync;
};
enum class Cursor { Auto, Default, Pointer, Text, ResizeHorizontal, ResizeVertical, Move };
struct Options {
    Size width = Size::Fit(), height = Size::Fit();
    float padding = 0, gap = 0;
    std::string className, css, id;
    // Buttons join the Tab order unless this is false.
    bool focusable = true;
    // Text wraps to the width it is given and reports the resulting height.
    bool wrap = false;
    // Disabled buttons are dimmed, ignore input and leave the Tab order.
    bool disabled = false;
    // Caps the width a wrapping label or a container takes, in units. Zero is no cap.
    float maxWidth = 0;
    // Cross-axis alignment inside Row and Column containers.
    Align align = Align::Start;
    // Pointer shape while hovering. Auto uses Pointer for buttons and Text for fields.
    Cursor cursor = Cursor::Auto;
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
struct Keyframes;
struct StyleSheetData;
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
    // Runs fn on the UI thread before the next frame. Safe to call from any thread.
    void post(std::function<void()> fn);
    SDL_Window* nativeHandle() const;
    SDL_GPUDevice* gpuDevice() const;
};
class App {
    Application platform_;
    std::vector<std::unique_ptr<View>> windows_;
    std::shared_ptr<const StyleSheetData> sheetData_;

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
    // Hint shown while a multi-line editor is empty.
    std::string placeholder;
    // Pointer shape while hovering the editor.
    Cursor cursor = Cursor::Text;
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
struct Scroll {
    float offset = 0;          // logical units from the top of the content
    float viewport = 0, content = 0; // sizes from the last frame, in units
    bool stick = false;        // follow new content while the user is at the end
    bool atEnd = true;         // cleared when the user scrolls away from the end
    bool wheeled = false;      // internal: wheel input arrived since the last frame
    std::vector<float> heights; // ListView row heights, NaN when not measured yet
    float heightWidth = 0;
    // Call when an item's height changes, or with no index for any structural change.
    void invalidate(int index = -1) {
        if (index >= 0 && index < int(heights.size()))
            heights[index] = std::numeric_limits<float>::quiet_NaN();
        else
            heights.clear();
    }
};
// Scrollable vertical content. Options::padding pads the content and gap spaces
// its children; className and css style the outer box. Wheel over the view scrolls it.
void ScrollView(Scroll& scroll, Options options, Content children);
// Vertical list that only builds and paints the rows near the viewport. Rows are
// full width and spaced by Options::gap. The item callback builds row content.
// Call Scroll::invalidate() when a row's height changes.
void ListView(Scroll& scroll, int count, std::function<void(int)> item, Options options = {});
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
// A clickable container: styled and focusable like Button, with any content.
// Clicking, Return or Space activates it. Useful for cards and list rows.
bool Clickable(std::string id, Options options, Content children);
// Shows the current value with a chevron and opens a list of options in a popup.
// Click or Return opens it; Up, Down, Return and Escape work in the popup.
// Returns true on the frame after a new option is chosen.
bool Select(std::string& value, const std::vector<std::string>& items, Options options = {});
// A segmented chip selector. The selected chip has a sliding, morphing
// indicator behind it. Style with Segment, SegmentActive and SegmentIndicator
// rules; options.padding is the horizontal inset inside each chip, gap spaces
// chips and height sets the chip height. Returns true when selection changes.
bool Segmented(std::string id, int& selected, const std::vector<std::string>& items,
               Options options = {});
constexpr Size Fill() { return Size::Fill(); }
constexpr Size Fixed(float value) { return Size::Fixed(value); }
constexpr Size Fit() { return Size::Fit(); }
} // namespace gui
