#include "ui/overflow_window.h"

#include <windowsx.h>

#include <dwmapi.h>

#include <algorithm>
#include <utility>

#include "app_ids.h"
#include "core/geometry.h"
#include "core/icon_color.h"
#include "core/jump_menu_layout.h"
#include "render/glass.h"
#include "render/jump_menu_paint.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

// Surveillance des clics hors du panneau, tant qu'il est ouvert. Pas de hook
// global : l'état des boutons de la souris est relu régulièrement.
constexpr UINT_PTR kWatchTimerId = 1;
constexpr UINT kWatchIntervalMs = 40;

bool MouseButtonsDown() noexcept {
    for (const int button : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) {
        if (GetAsyncKeyState(button) & 0x8000) {
            return true;
        }
    }
    return false;
}

}  // namespace

OverflowWindow::~OverflowWindow() {
    if (window_) {
        DestroyWindow(window_);
    }
}

bool OverflowWindow::Create(HINSTANCE instance, MouseHandler handler) noexcept {
    try {
        handler_ = std::move(handler);
    } catch (...) {
        return false;
    }
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &OverflowWindow::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kOverflowWindowClass;
    RegisterClassExW(&windowClass);
    window_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP,
        kOverflowWindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
    if (!window_) {
        return false;
    }
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUNDSMALL;
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners,
                          sizeof(corners));
    EnableBlurBehind(window_);
    return true;
}

void OverflowWindow::Show(const std::vector<TrayHost::Icon>& icons, const RECT& anchor,
                          int barTop, std::uint32_t colorization) noexcept {
    if (!window_) {
        return;
    }
    try {
        icons_ = icons;
        dpi_ = static_cast<int>(GetDpiForWindow(window_));
        if (dpi_ <= 0) {
            dpi_ = 96;
        }
        layout_ = LayoutOverflow(static_cast<int>(icons_.size()), dpi_);
    } catch (...) {
        Hide();
        return;
    }
    colorization_ = colorization;
    hover_ = -1;
    pressed_ = false;
    anchor_ = anchor;
    // Centré sur la flèche, juste au-dessus de la barre, sans sortir de l'écran.
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &monitor);
    const Rect screen{monitor.rcMonitor.left, monitor.rcMonitor.top, monitor.rcMonitor.right,
                      monitor.rcMonitor.bottom};
    const JumpMenuOrigin origin =
        PlaceJumpMenu({anchor.left, anchor.top, anchor.right, anchor.bottom}, barTop, screen,
                      layout_.width, layout_.height, dpi_);
    const bool opening = !visible_;
    visible_ = true;
    SetWindowPos(window_, HWND_TOPMOST, origin.x, origin.y, layout_.width, layout_.height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (opening) {
        NotifyVisibility();
    }
    buttonsDown_ = MouseButtonsDown();  // le clic qui vient d'ouvrir le panneau
    nativeMenu_.Start();
    SetTimer(window_, kWatchTimerId, kWatchIntervalMs, nullptr);
    Redraw();
}

void OverflowWindow::Hide() noexcept {
    if (visible_) {
        visible_ = false;
        KillTimer(window_, kWatchTimerId);
        ShowWindow(window_, SW_HIDE);
        surface_.Discard();
        icons_.clear();
        NotifyVisibility();
    }
}

void OverflowWindow::NotifyVisibility() noexcept {
    if (visibilityHandler_) {
        try {
            visibilityHandler_();
        } catch (...) {
        }
    }
}

void OverflowWindow::Redraw() noexcept {
    if (!visible_) {
        return;
    }
    try {
        surface_.Draw(window_, layout_.width, layout_.height, [&](ID2D1DeviceContext* context) {
            PaintJumpFrame(context, dpi_, colorization_, layout_.panel,
                           static_cast<float>(layout_.width),
                           static_cast<float>(layout_.height));
            PaintOverflowStrip(context, layout_.strip, layout_.panel, dpi_);
            const int iconSize = ScaleDip(kOverflowIconDip, dpi_);
            for (std::size_t i = 0; i < icons_.size() && i < layout_.cells.size(); ++i) {
                const Rect& cell = layout_.cells[i];
                if (static_cast<int>(i) == hover_) {
                    PaintPanelCellHover(context, cell, dpi_, pressed_);
                }
                const IconImage& image = *icons_[i].image;
                ComPtr<ID2D1Bitmap1> bitmap;
                if (SUCCEEDED(context->CreateBitmap(
                        D2D1::SizeU(image.width, image.height), image.pixels.data(),
                        image.width * 4,
                        D2D1::BitmapProperties1(
                            D2D1_BITMAP_OPTIONS_NONE,
                            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                              D2D1_ALPHA_MODE_PREMULTIPLIED)),
                        &bitmap))) {
                    const float x = static_cast<float>((cell.left + cell.right - iconSize) / 2);
                    const float y = static_cast<float>((cell.top + cell.bottom - iconSize) / 2);
                    PaintPanelIcon(context, bitmap.Get(),
                                   D2D1::RectF(x, y, x + static_cast<float>(iconSize),
                                               y + static_cast<float>(iconSize)),
                                   dpi_, MostlyLight(image.pixels));
                }
            }
            const Rect& native = layout_.nativeCell;
            if (hover_ == kOverflowNativeHit) {
                PaintPanelCellHover(context, native, dpi_, pressed_);
            }
            const int x = (native.left + native.right - iconSize) / 2;
            const int y = (native.top + native.bottom - iconSize) / 2;
            PaintNativeBarGlyph(context, {x, y, x + iconSize, y + iconSize}, dpi_);
        });
    } catch (...) {
    }
}

LRESULT CALLBACK OverflowWindow::WindowProc(HWND window, UINT message, WPARAM wParam,
                                            LPARAM lParam) noexcept {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<OverflowWindow*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self =
        reinterpret_cast<OverflowWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->HandleMessage(message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT OverflowWindow::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    switch (message) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_TIMER: {
            // Un bouton vient d'être enfoncé hors du panneau et de la flèche.
            const bool down = MouseButtonsDown();
            if (down && !buttonsDown_) {
                POINT cursor{};
                RECT panel{};
                GetCursorPos(&cursor);
                GetWindowRect(window_, &panel);
                if (!PtInRect(&panel, cursor) && !PtInRect(&anchor_, cursor)) {
                    Hide();
                    return 0;
                }
            }
            buttonsDown_ = down;
            if (nativeMenu_.Opened()) {
                Hide();  // ouvert au clavier : aucun clic à voir
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            hover_ = -1;
            pressed_ = false;
            Redraw();
            return 0;
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP: {
            const int x = GET_X_LPARAM(lParam);
            const int y = GET_Y_LPARAM(lParam);
            if (message == WM_MOUSEMOVE) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
                TrackMouseEvent(&track);
            }
            const int index = OverflowHitTest(layout_, x, y);
            const bool pressed = message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN ||
                                 message == WM_LBUTTONDBLCLK ||
                                 (message == WM_MOUSEMOVE && pressed_ && index == hover_);
            if (index != hover_ || pressed != pressed_) {
                hover_ = index;
                pressed_ = pressed;
                Redraw();
            }
            if (index == -1 || !handler_) {
                return 0;
            }
            POINT anchor{x, y};
            ClientToScreen(window_, &anchor);
            const std::uint64_t key =
                index == kOverflowNativeHit ? kNativeBarKey
                                            : icons_[static_cast<std::size_t>(index)].key;
            try {
                handler_(key, message, anchor);
            } catch (...) {
            }
            return 0;
        }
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
