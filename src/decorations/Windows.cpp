#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include "../Decorations.h"
#include <stdexcept>

namespace gui {
namespace {
// Keep WS_CAPTION and the system menu. Only extend the client area through
// the caption, leaving DWM in charge of the buttons and their hit targets.
class WindowsFrame final : public Decorations {
    HWND hwnd_;
    int height_ = 0;

    int metric(int id) const { return GetSystemMetricsForDpi(id, GetDpiForWindow(hwnd_)); }
    int border() const { return metric(SM_CYSIZEFRAME) + metric(SM_CXPADDEDBORDER); }
    bool titled() const { return (GetWindowLongPtrW(hwnd_, GWL_STYLE) & WS_CAPTION) == WS_CAPTION; }
    HRESULT extend() {
        height_ = titled() ? metric(SM_CYCAPTION) + (IsZoomed(hwnd_) ? 0 : border()) : 0;
        MARGINS m{0, 0, height_, 0};
        return DwmExtendFrameIntoClientArea(hwnd_, &m);
    }
    void recalc() {
        SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    static LRESULT CALLBACK procedure(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id,
                                      DWORD_PTR data) {
        auto& self = *reinterpret_cast<WindowsFrame*>(data);
        if (msg == WM_NCDESTROY) {
            RemoveWindowSubclass(hwnd, procedure, id);
            self.hwnd_ = nullptr;
            return DefSubclassProc(hwnd, msg, wp, lp);
        }
        if (!self.titled())
            return DefSubclassProc(hwnd, msg, wp, lp);
        if (msg == WM_NCCALCSIZE && wp) {
            auto& rect = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp)->rgrc[0];
            auto top = rect.top;
            DefSubclassProc(hwnd, msg, wp, lp);
            rect.top = top + (IsZoomed(hwnd) ? self.border() : 0);
            return 0;
        }
        LRESULT result = 0;
        if (DwmDefWindowProc(hwnd, msg, wp, lp, &result))
            return result;
        if (msg == WM_NCHITTEST) {
            POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &point);
            RECT client{};
            GetClientRect(hwnd, &client);
            if (PtInRect(&client, point)) {
                if (!IsZoomed(hwnd) && point.y < self.border() &&
                    (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_THICKFRAME)) {
                    if (point.x < self.border())
                        return HTTOPLEFT;
                    if (point.x >= client.right - self.border())
                        return HTTOPRIGHT;
                    return HTTOP;
                }
                if (point.y < self.height_)
                    return HTCAPTION;
                return HTCLIENT;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        if (msg == WM_DPICHANGED || msg == WM_SIZE || msg == WM_DWMCOMPOSITIONCHANGED)
            self.extend();
        return DefSubclassProc(hwnd, msg, wp, lp);
    }

  public:
    explicit WindowsFrame(SDL_Window* window)
        : hwnd_(static_cast<HWND>(SDL_GetPointerProperty(
              SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr))) {
        if (!hwnd_ || !SetWindowSubclass(hwnd_, procedure, 1, reinterpret_cast<DWORD_PTR>(this)))
            throw std::runtime_error("Cannot install Windows caption handler");
        if (FAILED(extend())) {
            RemoveWindowSubclass(hwnd_, procedure, 1);
            throw std::runtime_error("Cannot extend the DWM frame");
        }
        recalc();
    }
    ~WindowsFrame() override {
        if (!hwnd_)
            return;
        RemoveWindowSubclass(hwnd_, procedure, 1);
        MARGINS none{};
        DwmExtendFrameIntoClientArea(hwnd_, &none);
        recalc();
    }
    float prepare(float) override { return titled() ? float(height_) : 0; }
    void draw(Canvas canvas) override {
        if (titled())
            canvas.list.fillRect({0, 0, canvas.size.x, float(height_)}, {0, 0, 0});
    }
};
} // namespace
std::unique_ptr<Decorations> createDecorations(SDL_Window* window) {
    return std::make_unique<WindowsFrame>(window);
}
} // namespace gui
