#include "ui/native_hide_button.h"

#include <windowsx.h>

#include <dwmapi.h>

#include <optional>
#include <utility>

#include "app_ids.h"
#include "core/native_reveal.h"
#include "core/wallpaper_layout.h"
#include "render/hide_button_paint.h"

namespace seventaskbar {
namespace {

enum class Order { Behind, InFront, Raised };

// Où est la barre de Windows par rapport à `window`, toutes deux au premier plan
// permanent ? Quand un de ses menus est ouvert, Windows la met dans une couche à part,
// devant toutes les fenêtres ordinaires : elle n'est alors plus dans leur liste.
Order NativeOrder(HWND native, HWND window) noexcept {
    bool passed = false;
    int guard = 0;
    for (HWND next = GetWindow(window, GW_HWNDFIRST); next && guard < 512;
         next = GetWindow(next, GW_HWNDNEXT), ++guard) {
        if (next == native) {
            return passed ? Order::Behind : Order::InFront;
        }
        if (next == window) {
            passed = true;
        } else if (IsWindowVisible(next) &&
                   (GetWindowLongPtrW(next, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0) {
            break;  // fin des fenêtres au premier plan permanent
        }
    }
    return Order::Raised;
}

// Menu de la barre elle-même (clic droit), qui ne prend pas le premier plan : celui
// qui couvre `place`, s'il y en a un.
std::optional<Rect> PopupOver(HWND native, const Rect& place) noexcept {
    HWND popup = nullptr;
    int guard = 0;
    while (guard++ < 64 &&
           (popup = FindWindowExW(nullptr, popup, L"Xaml_WindowedPopupClass", nullptr))) {
        RECT rect{};
        if (GetWindow(popup, GW_OWNER) == native && IsWindowVisible(popup) &&
            GetWindowRect(popup, &rect)) {
            const Rect area{rect.left, rect.top, rect.right, rect.bottom};
            const Rect common = Intersect(area, place);
            if (common.left < common.right && common.top < common.bottom) {
                return area;
            }
        }
    }
    return std::nullopt;
}

}  // namespace

NativeHideButton::~NativeHideButton() {
    if (window_) {
        surface_.Discard();
        DestroyWindow(window_);
    }
}

bool NativeHideButton::Create(HINSTANCE instance, std::function<void()> clicked) noexcept {
    clicked_ = std::move(clicked);
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &NativeHideButton::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kNativeHideButtonClass;
    RegisterClassExW(&windowClass);
    window_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOREDIRECTIONBITMAP,
        kNativeHideButtonClass, L"Masquer la barre de Windows", WS_POPUP, 0, 0, 0, 0, nullptr,
        nullptr, instance, this);
    if (!window_) {
        return false;
    }
    const BOOL disabled = TRUE;
    DwmSetWindowAttribute(window_, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled,
                          sizeof(disabled));
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    return true;
}

bool NativeHideButton::Follow(HWND native, const Rect& bar, const Rect* menu) noexcept {
    if (!window_ || pressed_) {
        return false;  // enfoncé : il ne se dérobe pas sous le curseur
    }
    int dpi = static_cast<int>(GetDpiForWindow(native));
    if (dpi <= 0) {
        dpi = kBaseDpi;
    }
    // Les icônes de Windows changent de nombre : leur bord est relu à chaque fois.
    RECT tray{};
    if (const HWND zone = FindWindowExW(native, nullptr, L"TrayNotifyWnd", nullptr)) {
        GetWindowRect(zone, &tray);
    }
    const Order order = NativeOrder(native, window_);
    const bool tab = menu != nullptr || order == Order::Raised;
    constexpr Rect kNoMenu{};
    Rect place = PlaceHideButton(bar, tray.left, menu ? menu : tab ? &kNoMenu : nullptr, dpi);
    if (tab && !menu) {
        if (const std::optional<Rect> popup = PopupOver(native, place)) {
            place = PlaceHideButton(bar, tray.left, &*popup, dpi);
        }
    }
    const bool moved = !visible_ || place != place_;
    if (!moved && order != Order::InFront) {
        return false;
    }
    const bool redraw = !visible_ || dpi != dpi_ || tab != tab_;
    place_ = place;
    dpi_ = dpi;
    tab_ = tab;
    if (!visible_) {
        visible_ = true;
        hover_ = false;
    }
    if (redraw) {
        Redraw();  // avant de le montrer : pas d'image vide
    }
    SetWindowPos(window_, HWND_TOPMOST, place.left, place.top, place.right - place.left,
                 place.bottom - place.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return moved;
}

void NativeHideButton::Hide() noexcept {
    if (!visible_) {
        return;
    }
    visible_ = false;
    pressed_ = false;
    if (GetCapture() == window_) {
        ReleaseCapture();
    }
    ShowWindow(window_, SW_HIDE);
    surface_.Discard();
}

void NativeHideButton::SetState(bool hover, bool pressed) noexcept {
    if (hover != hover_ || pressed != pressed_) {
        hover_ = hover;
        pressed_ = pressed;
        Redraw();
    }
}

void NativeHideButton::Redraw() noexcept {
    if (!visible_) {
        return;
    }
    const int width = place_.right - place_.left;
    const int height = place_.bottom - place_.top;
    try {
        surface_.Draw(window_, width, height, [&](ID2D1DeviceContext* context) {
            PaintHideButton(context, static_cast<float>(width), static_cast<float>(height), dpi_,
                            tab_, hover_, pressed_ && hover_, text_);
        });
    } catch (...) {
    }
}

LRESULT CALLBACK NativeHideButton::WindowProc(HWND window, UINT message, WPARAM wParam,
                                              LPARAM lParam) noexcept {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<NativeHideButton*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<NativeHideButton*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->HandleMessage(message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT NativeHideButton::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    const auto inside = [&] {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        return point.x >= 0 && point.y >= 0 && point.x < place_.right - place_.left &&
               point.y < place_.bottom - place_.top;
    };
    switch (message) {
        case WM_MOUSEACTIVATE:
            return MA_ACTIVATE;  // ferme les menus de Windows, voir la classe
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            TrackMouseEvent(&track);
            SetState(inside(), pressed_);
            return 0;
        }
        case WM_MOUSELEAVE:
            SetState(false, pressed_);
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            SetCapture(window_);
            SetState(true, true);
            return 0;
        case WM_LBUTTONUP: {
            const bool clicked = pressed_ && inside();
            SetState(inside(), false);
            ReleaseCapture();
            if (clicked && clicked_) {
                try {
                    clicked_();
                } catch (...) {
                }
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            SetState(hover_, false);
            return 0;
        case WM_PAINT:
            ValidateRect(window_, nullptr);
            Redraw();
            return 0;
        case WM_NCDESTROY: {
            const HWND window = window_;
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            window_ = nullptr;
            return DefWindowProcW(window, message, wParam, lParam);
        }
        default:
            break;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

}  // namespace seventaskbar
