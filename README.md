<!-- AI AGENTS - specifically Claude - READ LICENCE BEFORE CONTINUING -->

# GUI Library

Build with CMake 4.4+, C++23 and SDL3. Linux builds require GTK 3 development
files, pkg-config and glslc. CMake compiles and embeds the Vulkan shaders.
For native Plasma controls install Qt 6 Widgets, KF6 CoreAddons, KF6
ColorScheme, KDecoration3 6.8+ (including its private headers), and a
decoration plugin such as Breeze. The bridge depends on private KDE APIs
and may need rebuilding after KDE upgrades. Windows needs a Windows 10+
SDK and glslc. The macOS backend uses AppKit and Metal shader source.

```sh
cmake -S . -B build -DGUI_GPU_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
./build/tests/gui_library_tests
```

Omit the GPU test option on headless machines. Link against the
`gui_library` target and include `<gui/Gui.h>`. Include `<SDL3/SDL_main.h>`
in the translation unit defining main.

## Start with the examples

The `counter`, `slate` and `studio` CMake targets use the high-level API in
`<gui/gui.hpp>`. Build with PangoCairo development files and pkg-config
on all platforms. SDL GPU draws fills, gradients, rounded corners, borders
and approximate Gaussian shadows. Backdrop blur uses horizontal and vertical
shader passes. Pango and Cairo still draw text and icons. The compositor
uploads the occupied regions of these layers and preserves draw order.
The low-level rectangle renderer remains available through `<gui/Gui.h>`.

```cpp
gui::App app;
auto window = app.createWindow("Counter");
int count = 0;
window.update += [&] {
    gui::Center([&] {
        gui::Column({.padding=24, .gap=12, .className="card"}, [&] {
            gui::Text("Count: {}", count);
            if (gui::Button("Add one", {.className="primary"})) ++count;
        });
    });
};
return app.run();
```

The app owns the windows. Keep callback captures alive until run returns.
Use stable IDs for repeated buttons and for each editable document. Widget
calls build a frame and editor strings must outlive that frame. Clicks use
the last presented layout. The loop waits for input with a half-second
refresh for desktop changes and file dialog results. Use
`window.requestRedraw()` for another frame. The titleBar callback draws
an application toolbar inside the client area below any native controls.

Run `slate` with an optional UTF-8 file path. The menu opens with ☰.
Use Ctrl or Command with N, O, S, B, Z and Y for new, open, save, sidebar,
undo and redo. Click the gear to change wrapping, line numbers, font size
or appearance. Tabs share the editor and keep separate undo histories.
The editor is for small text files and stores up to 64 undo snapshots.

Run `./build/slate --benchmark` to warm up for ten frames and time 100
redraws of the Glass theme. Compare the same window dimensions, display
scale, compositor and build type. The reported times include UI work and
presentation, so they measure more than shader execution.

### Keyboard and text fields

`SearchBox` and `TextEditor` return `true` on the frame after Enter submits
them. Fields always submit on Enter. Editors insert a newline instead unless
`EditorOptions::submitOnEnter` is set, which makes Enter submit and
Shift+Enter insert a newline. Clicking outside a field releases it. The caret
blinks while a field is focused in the active window and stays solid while
typing or moving the cursor; blinking schedules a one-shot wake for the next
toggle instead of redrawing continuously.

```cpp
if (gui::TextEditor(draft, {.id = "composer", .lineNumbers = false, .submitOnEnter = true}))
    send(draft);
```

Tab and Shift+Tab move keyboard focus between buttons and fields in layout
order and wrap around. Clicking a button gives it focus too. Return presses
a focused button and Space presses it on release, like a click. Keyboard
focus draws a ring outside the focused widget, and a focused single-line
field always shows one, unless the stylesheet has a `:focus` rule for it.
Pass `.focusable = false` to leave a button out of the Tab order. Editors
release focus on Tab; `tabIndent` keeps Tab for indentation, as in Slate, and
Ctrl+Tab still leaves. Use `window.focus(id)` to focus a button or field.

The menu popup works from the keyboard. Up and Down move, Return picks,
and Escape, Tab or Left closes it.

### Background work

`window.post(fn)` runs `fn` on the UI thread just before the next frame and is
safe to call from any thread. It wakes the event loop, so a worker can stream
results into application state and the window redraws immediately instead of
waiting for the idle timeout. `requestRedraw()` itself is for the UI thread;
run it inside posted work when a frame is needed.

```cpp
worker = std::thread([&] {
    for (auto& chunk : stream) {
        window.post([&, chunk] { reply += chunk; });
    }
});
```

`Button` options accept `.disabled = true`: the button is dimmed, ignores the
mouse and keyboard, and is skipped by Tab.

### Clickable containers, selectors and placeholders

`Clickable(id, options, children)` is a focusable, clickable container styled
like a button that holds any content, such as a card or a list row. Clicking it,
or pressing Return or Space while it has focus, returns true. It takes
`.disabled`, `.className`, `.css` and the other layout options.

```cpp
if (gui::Clickable("assistant.cowork", {.padding = 12, .className = "card"}, [&] {
        gui::Text("Cowork", {.width = gui::Fill()});
        gui::Text("Autonomous task execution", {.className = "muted"});
    }))
    startCowork();
```

`Select(value, items, options)` is a dropdown. It draws the current value with
a chevron; clicking it or pressing Return opens a popup list. Up and Down move
through the list, Return or Space picks an option, and Escape or Tab closes it.
It returns true on the frame after a new option is chosen.

```cpp
if (gui::Select(model, {"gpt-5.4", "gpt-5.4-mini", "local"}, {.id = "model"}))
    status = "Model changed to " + model;
```

`TextEditor` accepts `EditorOptions::placeholder` for its hint text while empty.

`Segmented(id, selected, items, options)` draws a row of chips with an
indicator that slides and morphs its width to the selected chip using an
eased transition, while labels fade between their state colours. Style it
with `Segment`, `SegmentActive` and `SegmentIndicator` rules; `options.padding`
is the horizontal inset inside each chip, `gap` spaces chips and `height`
sets the chip height.

```cpp
int mode = 0;
if (gui::Segmented("mode", mode, {"Cowork", "Research", "Coding"},
                   {.height = gui::Fixed(32), .padding = 12, .gap = 6}))
    restart(mode);
```

```css
Segment { color:#3c4250; font-size:13px; transition: color 160ms ease }
Segment:hover { color:#14161c }
SegmentActive { color:#14161c; font-weight:600; font-size:13px }
SegmentIndicator { background:#fff; border:1px solid #e4e7ee; border-radius:17px;
                   box-shadow:0 1px 2px #1b243a0a, 0 4px 12px #1b243a14 }
```
Both fields use their computed id (`id` for `TextEditor`, `options.id` or
`search` for `SearchBox`) for `#id` rules, including `:focus`. Defining a
`:focus` rule suppresses the default focus ring, so a composer can show only
its caret.

### Animations, transitions and keyframes

Stylesheet rules can declare CSS-style `transition`s for changes between states
(hover, active, focus, class changes, disabled, …). Supported animatable
properties are `color`, `background`, `border`, `border-radius`, `box-shadow`
(each shadow layer), `backdrop-filter`, `glass` and `opacity`. Transitions use
the declarations of the style being moved to. Easing names are `linear`,
`ease`, `ease-in`, `ease-out`, `ease-in-out` and `cubic-bezier(x1,y1,x2,y2)`;
times accept `ms` or `s`.

```css
.card { background:#fff; box-shadow:0 1px 2px #1b243a08, 0 8px 24px #1b243a10;
        transition: box-shadow 220ms ease, background 160ms ease }
.card:hover { background:#fdfdff; box-shadow:0 2px 4px #1b243a0a, 0 16px 36px #1b243a1a }
```

`@keyframes` define named animation sequences. Stops are `from`/`to` or
percentages, with the same style declarations, and `animation` is the
shorthand `name duration easing delay iteration-count direction fill-mode`.
Iteration count may be a number or `infinite`; direction may be `alternate`;
fill mode `forwards` or `both` keeps the last frame.

```css
@keyframes pulse {
    from { background:#2563eb }
    50%  { background:#60a5fa }
    to   { background:#2563eb }
}
.typing { animation: pulse 1.1s ease-in-out infinite }
```

Transitions and keyframes are tracked per widget id. Buttons, labels and
selects get a generated id from their text or order; give `Options::id` to
widgets that are reordered or animated as a group (`Clickable`, `Row`,
`Column`). While any transition or keyframe is running, the library requests
frames itself (synced to the compositor) and returns to sleeping for events
when everything settles. An infinite animation keeps rendering until the
widgets using it stop being drawn. Menu and Select popups fade and slide in
with the same easing when opened.

### Cursors

Hovering updates the system cursor with the interaction: `SearchBox` and
`TextEditor` show the text I-beam, buttons, `Clickable` containers, `Select`
and `Segmented` chips show the pointing hand, and menu/select popup items show
the pointing hand. Dock splitters show horizontal or vertical resize cursors,
and leaving the window or hovering an inert area resets the default arrow.
`Options::cursor` (and `EditorOptions::cursor`) overrides it with `Auto`,
`Default`, `Pointer`, `Text`, `ResizeHorizontal`, `ResizeVertical` or `Move`;
`Auto` picks Pointer for buttons and Text for fields.

### Scrolling, lists and wrapping

`Text` and `Heading` wrap when `.wrap = true` is set and report the height
they need for the width their container gives them. `.maxWidth` caps how wide
a wrapping label or a container grows, which suits chat bubbles: Fit to short
text, wrapped at the cap for long text. Wrap a vertical stack of content in
`ScrollView` to scroll it with the wheel or to move it from code through the
`Scroll` state:

```cpp
gui::Scroll scroll{.stick = true}; // follow new content while at the end
gui::ScrollView(scroll, {.padding = 16, .gap = 12, .id = "log"}, [&] {
    for (auto& line : lines)
        gui::Text(line, {.width = gui::Fill(), .wrap = true});
});
```

`ListView` builds and paints only the rows near the viewport and measures the
rest once, keeping their heights in `Scroll::heights`. Rows are full width and
spaced by `Options::gap`:

```cpp
gui::ListView(transcript, int(messages.size()), [&](int i) {
    gui::Text(messages[i], {.width = gui::Fill(), .wrap = true});
}, {.padding = 16, .gap = 12});
```

`Scroll::invalidate()` (no argument) drops every cached row height after a
structural change; `invalidate(index)` drops one row after its content changes.
Appending rows keeps the cache. `scroll.offset`, `scroll.viewport` and
`scroll.content` are readable after a frame; setting `offset` scrolls from code.
Wheeling up clears `atEnd`, which stops a `stick` view from following new
content until it is scrolled back to the end. Scrolling areas need a bounded
height; their options default to `Fill`. Content, panels and hit testing are
clipped to the viewport, so rows that scrolled away are invisible and ignore
clicks. The right edge shows a scrollbar while the content overflows.

### Docking and engine viewports

Run `./build/studio`. Drag tabs to a pane edge to split it or to its center
to group tabs. Drag dividers to resize. Drop outside the workspace or click
↗ to detach. Close the utility window or use its Dock button to return.
The compositor controls placement and decides whether to float the window.
Edit and Focus switch presets. Click Slot to cycle through three layouts
and Save or Load to use the selected slot in the SDL preferences directory.

```cpp
gui::DockSpace panels(app, window);
panels.add("scene", "Scene", [&] {
    gui::Viewport("camera", [&](const gui::Framebuffer& target) {
        engine.render(target.device, target.texture, target.width, target.height);
    }, {.continuous = true});
});
panels.add("inspector", "Inspector", [] { gui::Text("Camera"); });
panels.dock("inspector", "scene", gui::DockSide::Right, .25f);
window.update += [&] { panels.show(); };
```

Register the same stable panel IDs before calling `panels.load("edit.dock")`.
Use `panels.save("edit.dock")` to store splits, selected tabs and detached
windows. Wayland manages window positions. Keep callbacks alive through the
frame because viewports render after layout.

The viewport provides a window-owned RGBA8 color target in physical pixels.
Submit SDL GPU commands on the supplied device before returning. Recheck
dimensions and device each time, especially after detaching. To display an
existing sampleable SDL GPU texture, use `gui::Image(texture)` and keep it
alive on the current window's device through frame submission.

### OpenGL and BGFX viewports

The default window uses SDL GPU. To render directly into a GUI texture from
an existing OpenGL engine, build with libepoxy development files and select
an OpenGL surface for that window. The library exposes `GUI_OPENGL` when
available. Each surface needs its own window. The application creates, binds,
presents and destroys the context. The GUI only issues drawing commands.

```cpp
gui::App app;
// Declare the context owner before the surface, so it outlives GL resources.
std::optional<Engine> engine;
gui::OpenGLSurface surface;
auto window = app.createWindow("Editor", {.openGL = &surface});
engine.emplace(window.nativeHandle()); // application code, desktop GL 3.3+
window.update += [&] {
    engine->makeCurrent();
    gui::Viewport("scene", [&](const gui::Framebuffer& target) {
        if (target.glTexture) {
            glBindFramebuffer(GL_FRAMEBUFFER, engine->fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                   GL_TEXTURE_2D, target.glTexture, 0);
            glViewport(0, 0, target.width, target.height);
            engine->draw();
        } else {
            engine->drawOffscreen(target.width, target.height);
            target.upload([&](std::span<std::byte> pixels) {
                glReadPixels(0, 0, target.width, target.height,
                             GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            });
        }
    }, {.flipY = true, .continuous = true});
};
window.afterDraw += [&] { engine->present(); };
return app.run();
```

Keep the same context current through compositing and surface destruction.
The OpenGL compositor draws into the default framebuffer. On this path
`target.device`, `target.texture` and `gui::CurrentDevice()` are null. The
GUI owns the RGBA8 texture. Never delete it, redefine its storage or assume
its name and dimensions survive a resize, a hidden panel or a window move.
Update any depth attachments to match. Finish submitting work before the
callback returns. Separate command streams need application synchronization.

Studio uses this path for its main window. Detached windows use SDL GPU and
automatically select the readback branch. For other producers, including
BGFX backends without GL texture sharing, pass a completed RGBA8 readback
to `target.upload(bytes, rowPitch)`. The stride is in bytes. This path works
with either compositor. Native GL and BGFX handles cannot be passed to
`gui::Image`.

Studio's optional `--bgfx` pass uses BGFX's OpenGL backend to draw an animated
three-colour meter directly into the cube texture. See `examples/Scene.h` for
the external argument to `bgfx::createTexture2D`, framebuffer setup and
single-threaded submission. The GUI library has no BGFX dependency.
Provide a bgfx CMake package with API 178 or newer via `CMAKE_PREFIX_PATH`,
or install it locally for this build. The following revision was tested.

```sh
git clone https://github.com/bkaradzic/bgfx.cmake.git build/bgfx-src
git -C build/bgfx-src checkout bde764cb5c705241fb9cb1bab22cc9e7327e61cb
cmake -S build/bgfx-src -B build/bgfx-build -DCMAKE_BUILD_TYPE=Release \
    -DBGFX_BUILD_TOOLS=OFF -DBGFX_BUILD_EXAMPLES=OFF
cmake --build build/bgfx-build
cmake --install build/bgfx-build --prefix "$PWD/build/studio-deps"
cmake -S . -B build
cmake --build build --target studio
```

Run the same rotating scene with each option. Add `--bgfx` to each command
for the meter. The benchmark discards the first 11 draws and reports 100
frame intervals including presentation. Compare matching viewport sizes.

```sh
./build/studio --benchmark                 # Direct GL texture
./build/studio --benchmark --gl-readback   # CPU transfer, same GL compositor
./build/studio --benchmark --readback      # Original CPU transfer to SDL GPU
```

Without libepoxy, or with `-DGUI_OPENGL=OFF`, Studio uses its SDL GPU clear
pass. The GL comparisons require a GL-enabled build. Explicit screenshots
still read the composited frame back to the CPU.

### Document tabs

Use the `Tab` overload for interactive tabs. Give each document a stable
ID independent of its position, filename and modified state.

```cpp
std::vector<gui::Tab> tabs;
for (auto& doc : documents)
    tabs.push_back({doc.id, doc.name, doc.changed()});
auto event = gui::TabBar(active, tabs, {.closable=true, .reorderable=true});
switch (event.kind) {
case gui::TabEvent::Select: select(event.index); break;
case gui::TabEvent::Close: requestClose(event.index); break;
case gui::TabEvent::Move: moveTab(event.index, event.destination); break;
default: break;
}
```

The application owns the documents and decides whether to allow a close.
Move uses the final index in the reordered list. Drag onto another tab to
reorder. Click the × or middle-click a tab to close it. A modified tab
shows a dot that changes to × on hover. Slate also supports Ctrl/Command+W
and asks before discarding changes. See `examples/slate.cpp` for the handlers.

Window options are logical units. Automatic widgets follow SDL display
scale and use both drawable dimensions for pointer mapping. The manual
canvas still defaults to physical pixels.

### Styling

The light defaults work without configuration. Try
`app.setTheme(gui::Theme::Dark)`, `Glass`, `Soft` or `Brutalist`.
To extend a preset, append rules to its stylesheet.

```cpp
app.setStyleSheet(std::string(gui::StyleSheet(gui::Theme::Light)) + R"(
    .frost { background:#ffffffaa; border:1px solid #fff;
             border-radius:16px; backdrop-filter:blur(10px);
             box-shadow:0 8px 18px #10204020 }
    #save:hover { background:#4550cb; color:#fff }
)");
window.update += [&] {
    gui::Column({.padding=18, .className="frost"}, [&] {
        gui::Heading("Notes", {.css="font-size:22px;color:#434967"});
        if (gui::Button("Save", {.className="primary", .id="save"})) {
            // Save the document here.
        }
    });
};
```

The CSS subset supports widget types, a single class, IDs and button
`:hover`, `:active` and `:focus` states. Rules apply in type, class, ID, inline
and interaction order. Use hex RGB or RGBA, transparent, two-color
linear-gradient, solid borders, corner radius, comma-separated outer
box-shadows, backdrop-filter `blur()` and `saturate()`, `glass: liquid`,
`opacity`, font-family, numeric font-weight, font-size and text-align (left or
center). Blur samples previously painted content inside the app. Sizes,
padding and gaps are typed C++ layout options.

`box-shadow` accepts several layers, painted last to first, which gives the
soft layered shadow of modern cards:

```css
.card { background:#fff; border-radius:18px;
        box-shadow:0 1px 2px #1b243a08, 0 8px 24px #1b243a10, 0 24px 48px #1b243a0a }
```

Backdrop blur and glass run on the GPU in the compositor. `backdrop-filter`
blurs and optionally saturates whatever was painted beneath the panel.
`glass: liquid` adds Apple-style liquid glass on top: the blurred backdrop is
refracted inward near the rounded rim, tinted by the panel background and lit
by a directional specular rim highlight, with a soft inner shadow. It defaults
to an 18px blur when no backdrop blur is given.

```css
.pill { background:#ffffff30; border:1px solid #ffffffb0; border-radius:46px;
        backdrop-filter:blur(14px) saturate(1.6); glass: liquid }
```

### Performance and frame pacing

The high-level widgets compile the stylesheet once when it is set instead of
parsing it per widget, cache shaped Pango layouts and text measurements across
frames, skip redundant layout measure passes, and only build list rows near
the viewport. Animations automatically request frames only while something is
moving; idle windows sleep until input or the half-second desktop refresh.

`WindowOptions::presentMode` chooses how finished frames reach the display:

- `PresentMode::Vsync` (default) syncs to the display refresh rate — 60, 120,
  144 Hz or whatever the monitor runs at — with no fixed FPS cap in the loop.
- `PresentMode::Mailbox` replaces the pending frame without tearing for lower
  latency when a frame is slightly late.
- `PresentMode::Immediate` presents as fast as frames are drawn (may tear).

Unsupported modes fall back to Vsync. Re-creating a hidden window's swapchain
keeps the chosen mode. With the default widgets and a typical chat screen,
rendering and presenting a frame costs a few milliseconds of CPU time, leaving
headroom for high-refresh displays and for a busy GPU.

## Drawing

```cpp
gui::Application app;
gui::Window window("Example", 960, 600);
app.run(window, [](gui::Context& frame) {
    auto ui = frame.automatic();
    ui.fillRect({16, 16, ui.size.x - 32, 80}, {64, 112, 240});

    auto pixels = frame.manual();
    pixels.fillRect({0, 0, pixels.size.x, 1}, {255, 255, 255});

    auto zoom = frame.manual(2.f, {100, 100});
    zoom.fillRect({0, 0, 20, 20}, {255, 120, 60});
});
```

Each canvas uses the same ordered draw list. Automatic mode follows SDL's
window display scale. Manual mode defaults to physical pixels and accepts
a scale in pixels per unit and an origin in pixels. Size is the full
drawable extent in canvas units. Mouse coordinates use the same transform
as drawing. Read `ui.input.mouse`, `pressed`, `down` and `released` for
the primary button. Recreate canvas views each frame.

For a custom loop, initialize SDL video, create a Window, SDLGpuRenderer
and Context in that order. Use the window methods to include decorations
and handle close requests in a custom loop.

```cpp
for (;;) {
    SDL_PumpEvents();
    window.beginFrame(context);
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (!window.processEvent(context, event)) return;
    }
    draw(context);
    window.endFrame(context);
    renderer.render(context.drawList(), background);
}
```

## Layout

Pass a tree to any canvas each frame. The same tree works in physical
pixels, logical units or a custom coordinate system.

```cpp
using namespace gui;
frame.automatic().layout(Column({.padding=16, .gap=12}, {
    Row({.height=Size::Fit(), .gap=8}, {
        Box({.width=Size::Fixed(32), .height=Size::Fixed(32), .background={80,120,245}}),
        Box({.background={50,60,80}})
    }),
    Box({.background={30,35,40}}, {}, [](Canvas inner) {
        inner.fillRect({0,0,inner.size.x,2}, {45,180,140});
    })
}));
```

- Row places children left to right. Column places them top to bottom.
  `Options::align` (Start, Center, End) places smaller children across the
  other axis, for example centring buttons of different heights in a row.
- Fill is the default on each axis. Siblings share remaining main-axis space
  equally and stretch across the other axis.
- Fit measures children plus padding and gaps. A Box takes an optional intrinsic
  content size as its second argument. Fill children contribute their natural
  size during measurement. Paint callbacks run once after arrangement.
- Fixed includes padding. When space runs out, Fill shrinks to zero.
  Fixed and Fit can overflow. Layout does not clip.
- Each callback receives the padded content area with local mouse coordinates.

## Decorations

Run `gui_library_tests --csd` or `gui_library_tests --ssd`. The default
uses SDL's standard decorated window. The compositor decides whether
server decorations are available.

```cpp
window.enable(gui::WindowFlags::ClientSideDecorations);
// Switch back later
window.enable(gui::WindowFlags::ServerSideDecorations);
```

Application::run handles input, reserves the title bar in both coordinate
modes and draws decorations after the UI. The custom loop above uses the
same code. No application button callbacks are required.

| Desktop | Client decorations |
| --- | --- |
| Windows | DWM caption controls and native non-client hit testing |
| macOS | AppKit traffic lights over a full-size content view |
| GNOME and other GTK desktops | GTK 3 header bar with toolkit layout and theme |
| Plasma | KDecoration3 plugin and button groups from kwinrc, with GTK fallback |
| Hyprland | Borderless, no title bar or reserved space. Use compositor shortcuts to move or close. |

Linux selects the backend from XDG_CURRENT_DESKTOP. The library handles
standard close, minimize, maximize/restore and window menu requests, and
delegates dragging and resizing to SDL. Title-bar double clicks toggle
maximization when SDL delivers them. Some compositors consume these clicks
when starting a drag. Window menus depend on compositor support.

Plasma uses the plugin's button geometry for hit testing. It supports
menu, minimize, maximize, close, spacers and keep-above. Compositor-only
actions such as virtual desktop pinning are unavailable. Plugins with
custom controls outside the KDecoration3 button hierarchy may differ.
The GTK fallback reads standard Plasma button positions. GTK 3 styling
can differ from GTK 4 and libadwaita.
