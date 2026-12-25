#pragma once
#include <functional>
#include <memory>
#include <string>
#include <filesystem>
struct SDL_Window;
namespace gui {
class App;
struct AppWindow;
enum class DockSide { Tab, Left, Right, Top, Bottom };
class DockSpace {
    struct State;
    std::shared_ptr<State> state_;

  public:
    DockSpace(App&, AppWindow host);
    void add(std::string id, std::string title, std::function<void()> draw);
    void dock(const std::string& id, const std::string& relativeTo = {},
              DockSide side = DockSide::Tab, float fraction = 0.5f);
    void detach(const std::string& id, int width = 640, int height = 420);
    SDL_Window* detachedWindow(const std::string& id) const;
    void show();
    void save(const std::filesystem::path& file) const;
    void load(const std::filesystem::path& file);
};
} // namespace gui
