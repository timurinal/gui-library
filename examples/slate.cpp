#include <glib.h>
#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <deque>

namespace fs = std::filesystem;
using namespace gui;
#ifdef SLATE_TEST
void exercise(AppWindow window);
#endif
namespace {
struct Document {
    int id;
    std::string name, text, saved;
    fs::path path;
    bool changed() const { return text != saved; }
};
struct Selection {
    int saveId;
    std::string path;
};
struct Inbox {
    std::mutex lock;
    std::deque<Selection> files;
};
struct Request {
    std::shared_ptr<Inbox> inbox;
    int saveId;
};
void SDLCALL selected(void* data, const char* const* paths, int) {
    std::unique_ptr<Request> request(static_cast<Request*>(data));
    if (paths && paths[0]) {
        std::lock_guard lock(request->inbox->lock);
        request->inbox->files.push_back({request->saveId, paths[0]});
    }
}
constexpr auto theme = R"(
Window {background:#f8f9fb}
Button {background:transparent;font-size:14;border-radius:9}
.primary:hover {background:#404ac3}
.primary:active {background:#303893}
.chrome {background:#f1f2f5}
.treeHeader {background:transparent;color:#7a8496;font-size:13}
.treeItem {background:transparent;border-radius:9}
#create {background:transparent;border-radius:9}
#preferences {background:transparent;border-radius:9}
.tabIdle {background:transparent;border-radius:10}
.brand {background:#191b24;color:#fff;border-radius:10;text-align:center;font-weight:700}
.muted {font-size:13;color:#7a8496}
.selected {background:#e1e5f3;color:#354398;font-weight:600}
.tab {background:#ffffff;border:1px solid #e2e5ec;box-shadow:0 2px 4px #2739670a}
.sheet {background:#fff;border:1px solid #e2e5ed;border-radius:18;box-shadow:0 4px 14px #23335208}
.glass {background:#ffffffae;border:1px solid #ffffff;border-radius:18;backdrop-filter:blur(8px);box-shadow:0 6px 18px #29325b12}
.tint {background:linear-gradient(#dfe3ff,#edf7f4);border-radius:22}
)";
} // namespace
int main(int argc, char** argv) {
    App app;
    app.setStyleSheet(theme);
    auto window = app.createWindow("Slate", {.width = 1140,
                                             .height = 760,
                                             .minWidth = 760,
                                             .minHeight = 560,
                                             .decorations = DecorationMode::ClientSideDecorations});
    constexpr auto sample = R"(# Welcome to Slate

A small editor for your notes and code.

Start typing here, or choose a file from the sidebar.
The samples live in memory until you save them.

## Shortcuts

Ctrl + N    New document
Ctrl + O    Open a file
Ctrl + S    Save changes
Ctrl + B    Toggle the sidebar
Ctrl + Z    Undo
)";
    constexpr auto code =
        "#include <iostream>\n\nint main() {\n    std::cout << \"Hello, Slate!\";\n}\n";
    std::deque<Document> docs = {
        {0, "Welcome.md", sample, sample}, {1, "main.cpp", code, code}, {2, "Notes.txt", "", ""}};
    int active = 0, page = 0, nextId = 3, untitled = 1;
    bool expanded = true;
    bool sidebar = true, settings = false, wrap = true, numbers = true;
    float font = 16;
    int appearance = 0;
    constexpr const char* themes[] = {"Light", "Dark", "Glass", "Soft", "Brutalist"};
    std::string search, status = "Ready";
    auto inbox = std::make_shared<Inbox>();
    auto identifier = [&] { return "doc" + std::to_string(docs[active].id); };
    auto select = [&](int index) {
        active = index;
        settings = false;
        window.focus(identifier());
    };
    auto create = [&] {
        docs.push_back({nextId++, std::format("Untitled {}", untitled++)});
        select(int(docs.size() - 1));
        status = "New document";
    };
    auto open = [&](fs::path path) {
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            status = "Could not open file";
            return;
        }
        std::string text{std::istreambuf_iterator<char>(input), {}};
        if (input.bad() || text.contains('\0') ||
            !g_utf8_validate(text.data(), text.size(), nullptr)) {
            status = "Please choose a UTF-8 text file";
            return;
        }
        docs.push_back({nextId++, path.filename().string(), text, text, path});
        select(int(docs.size() - 1));
        status = "Opened";
    };
    auto save = [&](int index, fs::path path) {
        auto& doc = docs[index];
        if (!g_file_set_contents(path.string().c_str(), doc.text.data(), doc.text.size(),
                                 nullptr)) {
            status = "Could not save file";
            return;
        }
        doc.path = path;
        doc.name = path.filename().string();
        doc.saved = doc.text;
        status = "Saved";
    };
    auto saveAs = [&] {
        SDL_ShowSaveFileDialog(selected, new Request{inbox, docs[active].id}, window.nativeHandle(),
                               nullptr, 0, docs[active].name.c_str());
    };
    auto toggleSettings = [&] {
        settings = !settings;
        window.focus(settings ? "" : identifier());
    };
    auto closeTab = [&](int i) {
        if (docs[i].changed()) {
            SDL_MessageBoxButtonData buttons[] = {
                {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"}, {0, 1, "Discard changes"}};
            auto message = "Discard unsaved changes to " + docs[i].name + "?";
            SDL_MessageBoxData box{SDL_MESSAGEBOX_WARNING,
                                   window.nativeHandle(),
                                   "Slate",
                                   message.c_str(),
                                   2,
                                   buttons};
            int choice = 0;
            if (!SDL_ShowMessageBox(&box, &choice) || choice != 1)
                return;
        }
        window.forgetEditor("doc" + std::to_string(docs[i].id));
        docs.erase(docs.begin() + i);
        if (docs.empty())
            create();
        else {
            if (active > i)
                --active;
            if (active >= int(docs.size()))
                --active;
            if (!settings)
                select(active);
        }
    };
    window.onClose([&] {
        if (!std::ranges::any_of(docs, &Document::changed))
            return true;
        SDL_MessageBoxButtonData buttons[] = {
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"}, {0, 1, "Discard changes"}};
        SDL_MessageBoxData msg{SDL_MESSAGEBOX_WARNING,
                               window.nativeHandle(),
                               "Slate",
                               "Close all documents and discard unsaved changes?",
                               2,
                               buttons};
        int choice = 0;
        return SDL_ShowMessageBox(&msg, &choice) && choice == 1;
    });
    window.setMenu({{"File",
                     {{"New", SDLK_N, create},
                      {"Open…", SDLK_O,
                       [&] {
                           SDL_ShowOpenFileDialog(selected, new Request{inbox, -1},
                                                  window.nativeHandle(), nullptr, 0, nullptr,
                                                  false);
                       }},
                      {"Save", SDLK_S,
                       [&] {
                           if (docs[active].path.empty())
                               saveAs();
                           else
                               save(active, docs[active].path);
                       }},
                      {"Save as…", 0, saveAs},
                      {"Close tab", SDLK_W, [&] { closeTab(active); }},
                      {"Quit", SDLK_Q, [&] { window.close(); }}}},
                    {"Edit",
                     {{"Undo", SDLK_Z, [&] { window.edit(SDLK_Z); }},
                      {"Redo", SDLK_Y, [&] { window.edit(SDLK_Y); }},
                      {"Cut", SDLK_X, [&] { window.edit(SDLK_X); }},
                      {"Copy", SDLK_C, [&] { window.edit(SDLK_C); }},
                      {"Paste", SDLK_V, [&] { window.edit(SDLK_V); }}}},
                    {"View",
                     {{"Sidebar", SDLK_B, [&] { sidebar = !sidebar; }},
                      {"Word wrap", 0, [&] { wrap = !wrap; }},
                      {"Settings", SDLK_COMMA, toggleSettings}}}});
    select(0);
    bool benchmark = argc > 1 && std::string_view(argv[1]) == "--benchmark";
    if (argc > 1 && !benchmark)
        open(argv[1]);
    window.titleBar += [&] {
        Row({.width = Fill(), .padding = 8, .gap = 5, .className = "chrome"}, [&] {
            MenuButton();
            if (Button("◧", {.id = "sidebar"}))
                sidebar = !sidebar;
            std::vector<Tab> tabs;
            for (auto& doc : docs)
                tabs.push_back({std::to_string(doc.id), doc.name, doc.changed()});
            int visible = std::max(1, int(WindowSize().x - 300) / 157);
            auto event = TabBar(settings ? -1 : active, tabs, {.visible = visible, .width = 152});
            if (event.kind == TabEvent::Select)
                select(event.index);
            if (event.kind == TabEvent::Close)
                closeTab(event.index);
            if (event.kind == TabEvent::Move) {
                auto moved = std::move(docs[event.index]);
                docs.erase(docs.begin() + event.index);
                docs.insert(docs.begin() + event.destination, std::move(moved));
                select(event.destination);
            }
            if (Button("+", {.id = "new"}))
                create();
            Spacer();
            if (Button("⚙", {.css = "font-size:19", .id = "settings"}))
                toggleSettings();
        });
    };
    window.update += [&] {
        {
            std::lock_guard lock(inbox->lock);
            while (!inbox->files.empty()) {
                auto [id, path] = inbox->files.front();
                inbox->files.pop_front();
                if (id < 0)
                    open(path);
                else if (auto it = std::ranges::find(docs, id, &Document::id); it != docs.end())
                    save(int(it - docs.begin()), path);
                window.requestRedraw();
            }
        }
        Row({.width = Fill(), .height = Fill()}, [&] {
            if (sidebar)
                Sidebar(
                    {.width = Fixed(232), .padding = 16, .gap = 10, .className = "chrome"}, [&] {
                        Row({.gap = 10}, [&] {
                            Text("S",
                                 {.width = Fixed(36), .height = Fixed(36), .className = "brand"});
                            Heading("Slate", {.height = Fixed(36), .css = "font-size:20"});
                        });
                        if (Button("＋  New document",
                                   {.width = Fill(), .css = "text-align:left", .id = "create"}))
                            create();
                        SearchBox("Search files…", search, {.width = Fill()});
                        Tree("Open files", expanded, [&] {
                            std::vector<int> matches;
                            for (int i = 0; i < int(docs.size()); ++i)
                                if (docs[i].name.contains(search))
                                    matches.push_back(i);
                            int perPage = std::max(1, int(WindowSize().y - 402) / 48);
                            int pages = std::max(1, (int(matches.size()) + perPage - 1) / perPage);
                            page = std::clamp(page, 0, pages - 1);
                            for (int j = page * perPage;
                                 j < std::min((page + 1) * perPage, int(matches.size())); ++j) {
                                int i = matches[j];
                                auto& d = docs[i];
                                if (TreeItem(d.name + (d.changed() ? " •" : ""),
                                             i == active && !settings,
                                             "file" + std::to_string(d.id)))
                                    select(i);
                            }
                            if (matches.empty())
                                Text("No matching files", {.className = "muted"});
                            if (pages > 1)
                                Row({.gap = 8}, [&] {
                                    if (Button("‹", {.id = "files.back"}) && page > 0)
                                        --page;
                                    Text(std::format("{} / {}", page + 1, pages),
                                         {.height = Fixed(38)});
                                    if (Button("›", {.id = "files.next"}) && page + 1 < pages)
                                        ++page;
                                });
                        });
                        Spacer();
                        if (Button(
                                "⚙   Settings",
                                {.width = Fill(), .css = "text-align:left", .id = "preferences"}))
                            toggleSettings();
                    });
            Column({.width = Fill(), .height = Fill(), .padding = 20, .gap = 12}, [&] {
                if (settings) {
                    Center([&] {
                        Column({.padding = 14, .className = "tint"}, [&] {
                            Column(
                                {.width = Fixed(350),
                                 .padding = 24,
                                 .gap = 16,
                                 .className = "glass"},
                                [&] {
                                    Heading("Editor settings");
                                    if (Button(std::string("Appearance    ") + themes[appearance] +
                                                   "   ›",
                                               {.width = Fill(), .id = "theme"})) {
                                        appearance = (appearance + 1) % std::size(themes);
                                        app.setStyleSheet(
                                            std::string(theme) +
                                            std::string(StyleSheet(Theme(appearance))));
                                    }
                                    if (Button(numbers ? "✓  Line numbers" : "Show line numbers",
                                               {.width = Fill(), .id = "lines"}))
                                        numbers = !numbers;
                                    if (Button(wrap ? "✓  Word wrap" : "Enable word wrap",
                                               {.width = Fill(), .id = "wrap"}))
                                        wrap = !wrap;
                                    Row({.width = Fill(), .gap = 8}, [&] {
                                        Text(std::format("Font size    {}", font),
                                             {.height = Fixed(38)});
                                        Spacer();
                                        if (Button("−"))
                                            font = std::max(11.f, font - 1);
                                        if (Button("+"))
                                            font = std::min(28.f, font + 1);
                                    });
                                    if (Button("Done", {.width = Fill(), .className = "primary"}))
                                        toggleSettings();
                                });
                        });
                    });
                } else {
                    auto& doc = docs[active];
                    Row({.width = Fill()}, [&] {
                        Heading(doc.name, {.width = Fill(), .css = "font-size:20"});
                        Text(doc.changed() ? "Unsaved changes" : status,
                             {.height = Fixed(28), .className = "muted"});
                    });
                    Column({.width = Fill(), .height = Fill(), .padding = 12, .className = "sheet"},
                           // The editor indents with Tab like an IDE; Ctrl+Tab moves focus out.
                    [&] { TextEditor(doc.text, {identifier(), wrap, numbers, font, false, true}); });
                    StatusBar([&] {
                        Text(std::format("{} lines", std::ranges::count(doc.text, '\n') + 1),
                             {.className = "muted"});
                        Spacer();
                        Text("UTF-8", {.className = "muted"});
                        Text(wrap ? "Wrap on" : "Wrap off", {.className = "muted"});
                    });
                }
            });
        });
    };
#ifdef SLATE_TEST
    exercise(window);
#endif
    std::vector<double> timings;
    Uint64 previous = 0;
    if (benchmark) {
        app.setStyleSheet(std::string(theme) + std::string(StyleSheet(Theme::Glass)));
        window.afterDraw += [&] {
            auto now = SDL_GetTicksNS();
            if (previous)
                timings.push_back(double(now - previous) / 1e6);
            previous = now;
            if (timings.size() == 110) {
                auto begin = timings.begin() + 10;
                std::sort(begin, timings.end());
                double total = 0;
                for (auto it = begin; it != timings.end(); ++it)
                    total += *it;
                int w, h;
                SDL_GetWindowSizeInPixels(window.nativeHandle(), &w, &h);
                SDL_Log("Slate Glass %dx%d 100 frames mean %.2f median %.2f p95 %.2f ms", w, h,
                        total / 100, begin[49], begin[94]);
                window.close();
            } else
                window.requestRedraw();
        };
    }
    return app.run();
}
