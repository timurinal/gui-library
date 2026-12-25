#include "Linux.h"
#include "../DecorationOrder.h"
#include <gtk/gtk.h>
#include <cmath>
#include <stdexcept>
#include <tuple>

namespace gui {
namespace {
// Preserve KWin ordering even when the native plugin is unavailable.
std::string gtkOrder() {
    auto* config = g_key_file_new();
    std::string file = std::string(g_get_user_config_dir()) + "/kwinrc";
    g_key_file_load_from_file(config, file.c_str(), G_KEY_FILE_NONE, nullptr);
    auto read = [&](const char* key, const char* fallback) {
        auto* value = g_key_file_get_string(config, "org.kde.kdecoration2", key, nullptr);
        std::string group;
        for (char c : detail::buttons(value ? value : fallback, true)) {
            if (c == '_')
                continue;
            if (!group.empty())
                group += ',';
            group += c == 'X' ? "close" : c == 'I' ? "minimize" : c == 'A' ? "maximize" : "menu";
        }
        g_free(value);
        return group;
    };
    auto order = read("ButtonsOnLeft", "M") + ":" + read("ButtonsOnRight", "IAX");
    g_key_file_free(config);
    return order;
}

class GtkBar final : public TitleBar {
    GtkWidget *host_, *header_;
    std::tuple<int, float, char, char, SDL_WindowFlags, std::string> last_;
    Uint64 refresh_{};
    bool maximized_{};
    char hover_{}, pressed_{};
    void collect(GtkWidget* widget) {
        if (!gtk_widget_get_visible(widget))
            return;
        if (GTK_IS_BUTTON(widget)) {
            auto* style = gtk_widget_get_style_context(widget);
            char action = gtk_style_context_has_class(style, "close")      ? 'X'
                          : gtk_style_context_has_class(style, "minimize") ? 'I'
                          : gtk_style_context_has_class(style, "maximize") ? 'A'
                                                                           : 'M';
            if (action == 'A') {
                auto* image = gtk_bin_get_child(GTK_BIN(widget));
                if (GTK_IS_IMAGE(image))
                    gtk_image_set_from_icon_name(GTK_IMAGE(image),
                                                 maximized_ ? "window-restore-symbolic"
                                                            : "window-maximize-symbolic",
                                                 GTK_ICON_SIZE_MENU);
            }
            int x = 0, y = 0;
            gtk_widget_translate_coordinates(widget, header_, 0, 0, &x, &y);
            buttons.push_back({action,
                               {float(x), float(y), float(gtk_widget_get_allocated_width(widget)),
                                float(gtk_widget_get_allocated_height(widget))}});
            gtk_widget_unset_state_flags(
                widget, GtkStateFlags(GTK_STATE_FLAG_PRELIGHT | GTK_STATE_FLAG_ACTIVE));
            if (hover_ == action)
                gtk_widget_set_state_flags(
                    widget, pressed_ == action ? GTK_STATE_FLAG_ACTIVE : GTK_STATE_FLAG_PRELIGHT,
                    FALSE);
        } else if (GTK_IS_CONTAINER(widget)) {
            gtk_container_forall(
                GTK_CONTAINER(widget),
                [](GtkWidget* child, gpointer self) { static_cast<GtkBar*>(self)->collect(child); },
                this);
        }
    }

  public:
    GtkBar() {
        if (!gtk_init_check(nullptr, nullptr))
            throw std::runtime_error("GTK display unavailable");
        host_ = gtk_offscreen_window_new();
        header_ = gtk_header_bar_new();
        gtk_container_add(GTK_CONTAINER(host_), header_);
        gtk_style_context_add_class(gtk_widget_get_style_context(header_), "titlebar");
        gtk_header_bar_set_has_subtitle(GTK_HEADER_BAR(header_), FALSE);
        gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header_), TRUE);
        gtk_widget_show(header_);
        gtk_widget_show(host_);
    }
    ~GtkBar() override { gtk_widget_destroy(host_); }
    void update(SDL_Window* window, int width, float scale, char hover, char pressed) override {
        while (g_main_context_iteration(nullptr, false)) {
        }
        auto flags = SDL_GetWindowFlags(window);
        std::string title = SDL_GetWindowTitle(window);
        auto key = std::make_tuple(width, scale, hover, pressed, flags, title);
        if (key == last_ && SDL_GetTicks() < refresh_)
            return;
        last_ = key;
        refresh_ = SDL_GetTicks() + 500;
        const char* desktop = g_getenv("XDG_CURRENT_DESKTOP");
        if (desktop && std::string_view(desktop).contains("KDE"))
            gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(header_), gtkOrder().c_str());
        maximized_ = flags & SDL_WINDOW_MAXIMIZED;
        gtk_window_set_resizable(GTK_WINDOW(host_), flags & SDL_WINDOW_RESIZABLE);
        gtk_header_bar_set_title(GTK_HEADER_BAR(header_), title.c_str());
        auto* style = gtk_widget_get_style_context(header_);
        if (flags & SDL_WINDOW_MAXIMIZED)
            gtk_style_context_add_class(style, "maximized");
        else
            gtk_style_context_remove_class(style, "maximized");
        if (flags & SDL_WINDOW_INPUT_FOCUS)
            gtk_widget_unset_state_flags(header_, GTK_STATE_FLAG_BACKDROP);
        else
            gtk_widget_set_state_flags(header_, GTK_STATE_FLAG_BACKDROP, FALSE);
        int h = 0;
        gtk_widget_get_preferred_height_for_width(header_, width, nullptr, &h);
        height = h;
        GtkAllocation bounds{0, 0, width, h};
        gtk_widget_size_allocate(header_, &bounds);
        hover_ = hover;
        pressed_ = pressed;
        buttons.clear();
        collect(header_);
        gtk_widget_size_allocate(header_, &bounds);
        const int wpx = std::round(width * scale), hpx = std::round(h * scale);
        auto* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, wpx, hpx);
        auto* cr = cairo_create(surface);
        cairo_scale(cr, scale, scale);
        gtk_widget_draw(header_, cr);
        cairo_destroy(cr);
        cairo_surface_flush(surface);
        raster(reinterpret_cast<Uint32*>(cairo_image_surface_get_data(surface)), wpx, hpx,
               cairo_image_surface_get_stride(surface) / 4);
        cairo_surface_destroy(surface);
    }
};
} // namespace
std::unique_ptr<TitleBar> gtkBar() { return std::make_unique<GtkBar>(); }
} // namespace gui
