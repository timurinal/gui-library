#include "Editor.h"
#include "rendering/Effects.h"
#include <algorithm>
#include <cmath>
#include <ranges>

namespace gui {
void Editor::paint(cairo_t* cr, Rect r, Look look, std::string& text, std::string placeholder,
                   bool focused, bool multiline, bool wrap, bool numbers, double now,
                   bool windowActive, double& wakeAt) {
    if (focused && !wasFocused)
        caretEpoch = now; // solid while the field is first focused or typing
    wasFocused = focused;
    if (!events.empty())
        caretEpoch = now;
    look.panel(cr, r);
    Effects::get(cr)->ink.push_back(r);
    cairo_save(cr);
    cairo_rectangle(cr, r.x, r.y, r.width, r.height);
    cairo_clip(cr);
    float gutter = numbers ? 58 : 12;
    float left = r.x + gutter, top = r.y + (multiline ? 16 : (r.height - look.font * 1.28f) / 2);
    auto* layout = pango_cairo_create_layout(cr);
    auto* font = pango_font_description_new();
    pango_font_description_set_family(font, look.family.c_str());
    pango_font_description_set_absolute_size(font, look.font * PANGO_SCALE);
    pango_layout_set_font_description(layout, font);
    pango_font_description_free(font);
    if (wrap && multiline) {
        pango_layout_set_width(layout, std::max(1.f, r.width - gutter - 12) * PANGO_SCALE);
        pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    }
    if (multiline)
        pango_layout_set_spacing(layout, 5 * PANGO_SCALE);
    auto refresh = [&] {
        pango_layout_set_text(layout, text.c_str(), int(text.size()));
        cursor = std::min(cursor, int(text.size()));
        anchor = std::min(anchor, int(text.size()));
    };
    refresh();
    auto pos = [&](int index) {
        PangoRectangle box{};
        pango_layout_get_cursor_pos(layout, index, &box, nullptr);
        pango_extents_to_pixels(&box, nullptr);
        return box;
    };
    auto xy = [&](double x, double y) {
        int index = 0, trailing = 0;
        pango_layout_xy_to_index(layout, x * PANGO_SCALE, y * PANGO_SCALE, &index, &trailing);
        while (trailing-- && index < int(text.size()))
            index = g_utf8_next_char(text.data() + index) - text.data();
        return index;
    };
    auto remember = [&](std::vector<Snapshot>& stack) {
        if (stack.size() >= 64)
            stack.erase(stack.begin());
        stack.push_back({text, cursor});
    };
    auto replace = [&](std::string value) {
        // Text input may deliver Return as "\r". Keep pasted line endings normal.
        std::erase(value, '\r');
        if (!multiline)
            std::replace(value.begin(), value.end(), '\n', ' ');
        remember(undo);
        redo.clear();
        int start = std::min(cursor, anchor);
        text.replace(start, std::abs(cursor - anchor), value);
        anchor = cursor = start + int(value.size());
        refresh();
    };
    for (auto& e : events) {
        reveal = true;
        auto key = e.key;
        bool ctrl = e.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI);
        auto prev = [&] {
            return cursor ? int(g_utf8_prev_char(text.data() + cursor) - text.data()) : 0;
        };
        auto next = [&] {
            return cursor < int(text.size())
                       ? int(g_utf8_next_char(text.data() + cursor) - text.data())
                       : cursor;
        };
        if (e.point) {
            cursor = xy(e.point->x - left + pan, e.point->y - top + scroll);
            if (!e.extend)
                anchor = cursor;
        } else if (!e.insert.empty())
            replace(e.insert);
        else if (ctrl && key == SDLK_A) {
            anchor = 0;
            cursor = int(text.size());
        } else if (ctrl && (key == SDLK_C || key == SDLK_X)) {
            if (cursor != anchor) {
                SDL_SetClipboardText(
                    text.substr(std::min(anchor, cursor), std::abs(cursor - anchor)).c_str());
                if (key == SDLK_X)
                    replace("");
            }
        } else if (ctrl && key == SDLK_V) {
            auto* s = SDL_GetClipboardText();
            if (s && *s)
                replace(s);
            SDL_free(s);
        } else if (ctrl && (key == SDLK_Z || key == SDLK_Y)) {
            bool forward = key == SDLK_Y || (e.mod & SDL_KMOD_SHIFT);
            auto& stack = forward ? redo : undo;
            if (!stack.empty()) {
                remember(forward ? undo : redo);
                text = std::move(stack.back().text);
                cursor = anchor = stack.back().cursor;
                stack.pop_back();
                refresh();
            }
        } else if (key == SDLK_BACKSPACE || key == SDLK_DELETE) {
            if (cursor == anchor)
                anchor = key == SDLK_BACKSPACE ? prev() : next();
            if (cursor != anchor)
                replace("");
        } else if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && multiline)
            replace("\n");
        else if (key == SDLK_TAB && multiline)
            replace("    ");
        else {
            auto box = pos(cursor);
            if (key == SDLK_LEFT)
                cursor = prev();
            else if (key == SDLK_RIGHT)
                cursor = next();
            else if (key == SDLK_HOME)
                cursor = ctrl ? 0 : xy(0, box.y + 1);
            else if (key == SDLK_END)
                cursor = ctrl ? int(text.size()) : xy(100000, box.y + 1);
            else if (key == SDLK_UP || key == SDLK_DOWN)
                cursor = xy(box.x, box.y + (key == SDLK_UP ? -5 : box.height + 5));
            else
                continue;
            if (!(e.mod & SDL_KMOD_SHIFT))
                anchor = cursor;
        }
    }
    events.clear();
    int w, h;
    pango_layout_get_pixel_size(layout, &w, &h);
    auto caret = pos(cursor);
    if (reveal) {
        if (caret.y < scroll)
            scroll = caret.y;
        else if (caret.y + caret.height > scroll + r.height - 32)
            scroll = caret.y + caret.height - r.height + 32;
        pan = std::max(
            0., std::min(double(caret.x), std::max(pan, double(caret.x - r.width + gutter + 16))));
        reveal = false;
    }
    scroll = multiline ? std::clamp(scroll, 0., std::max(0., double(h - r.height + 32))) : 0;
    if (wrap && multiline)
        pan = 0;
    if (numbers) {
        auto line = look;
        line.ink = {144, 151, 169};
        line.font *= .9;
        int index = 0, n = 1;
        while (index <= int(text.size())) {
            auto box = pos(index);
            if (top + box.y - scroll > r.y + r.height)
                break;
            if (top + box.y + box.height >= r.y + scroll)
                line.label(cr, std::to_string(n++),
                           {r.x + 16, float(top + box.y - scroll), 36, float(box.height)});
            else
                n++;
            auto j = text.find('\n', index);
            if (j == text.npos)
                break;
            index = int(j + 1);
        }
    }
    cairo_rectangle(cr, left, r.y, std::max(0.f, r.width - gutter - 6), r.height);
    cairo_clip(cr);
    cairo_translate(cr, left - pan, top - scroll);
    if (focused && anchor != cursor) {
        auto start = pos(std::min(cursor, anchor)), end = pos(std::max(cursor, anchor));
        source(cr, {198, 212, 252});
        if (start.y == end.y)
            cairo_rectangle(cr, start.x, start.y, end.x - start.x, start.height);
        else {
            cairo_rectangle(cr, start.x, start.y, w - start.x, start.height);
            cairo_rectangle(cr, 0, start.y + start.height, w, end.y - start.y - start.height);
            cairo_rectangle(cr, 0, end.y, end.x, end.height);
        }
        cairo_fill(cr);
    }
    source(cr, look.ink);
    if (text.empty()) {
        source(cr, {138, 145, 163});
        pango_layout_set_text(layout, placeholder.c_str(), -1);
    }
    cairo_move_to(cr, 0, 0);
    pango_cairo_show_layout(cr, layout);
    bool showCaret = false;
    if (focused && windowActive) {
        constexpr double period = 530.0;
        double elapsed = now - caretEpoch;
        double phase = elapsed > 0 ? std::fmod(elapsed, period * 2.0) : 0.0;
        showCaret = elapsed <= 0 || phase < period;
        double next = now + (showCaret ? period - phase : period * 2.0 - phase);
        if (next <= now)
            next = now + 1.0;
        wakeAt = wakeAt > 0 ? std::min(wakeAt, next) : next;
    }
    if (showCaret) {
        source(cr, look.ink);
        cairo_rectangle(cr, caret.x, caret.y, 1.5, caret.height);
        cairo_fill(cr);
    }
    cairo_restore(cr);
    g_object_unref(layout);
}
} // namespace gui
