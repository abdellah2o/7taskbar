#include "ui/overflow_window.h"

#include <windowsx.h>

#include <dwmapi.h>

#include <algorithm>
#include <utility>

#include "app_ids.h"
#include "core/geometry.h"
#include "render/glass.h"
#include "render/metrics.h"
#include "render/notification_paint.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr int kColumns = 4;
constexpr int kCellDip = 32;
constexpr int kIconDip = 16;
constexpr int kMarginDip = 6;
constexpr UINT_PTR kCloseTimerId = 1;
constexpr UINT kCloseDelayMs = 700;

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

RECT OverflowWindow::CellRect(std::size_t index) const noexcept {
    const int dpi = static_cast<int>(GetDpiForWindow(window_));
    const int cell = ScaleDip(kCellDip, dpi);
    const int margin = ScaleDip(kMarginDip, dpi);
    const int column = static_cast<int>(index) % kColumns;
    const int row = static_cast<int>(index) / kColumns;
    return {margin + column * cell, margin + row * cell, margin + (column + 1) * cell,
            margin + (row + 1) * cell};
}

void OverflowWindow::Show(const std::vector<TrayHost::Icon>& icons, POINT anchor,
                          std::uint32_t colorization) noexcept {
    if (!window_ || icons.empty()) {
        Hide();
        return;
    }
    try {
        icons_ = icons;
    } catch (...) {
        Hide();
        return;
    }
    colorization_ = colorization;
    hover_ = -1;
    const int dpi = static_cast<int>(GetDpiForWindow(window_));
    const int count = static_cast<int>(icons_.size());
    const int columns = std::min(kColumns, count);
    const int rows = (count + kColumns - 1) / kColumns;
    const int cell = ScaleDip(kCellDip, dpi);
    const int margin = ScaleDip(kMarginDip, dpi);
    width_ = columns * cell + 2 * margin;
    height_ = rows * cell + 2 * margin;
    visible_ = true;
    SetWindowPos(window_, HWND_TOPMOST, anchor.x - width_ / 2, anchor.y - height_, width_,
                 height_, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    // Fermeture automatique si la souris ne vient jamais.
    SetTimer(window_, kCloseTimerId, kCloseDelayMs * 4, nullptr);
    Redraw();
}

void OverflowWindow::Hide() noexcept {
    if (visible_) {
        visible_ = false;
        KillTimer(window_, kCloseTimerId);
        ShowWindow(window_, SW_HIDE);
        surface_.Discard();
        icons_.clear();
    }
}

void OverflowWindow::Redraw() noexcept {
    if (!visible_) {
        return;
    }
    try {
        const int dpi = static_cast<int>(GetDpiForWindow(window_));
        surface_.Draw(window_, width_, height_, [&](ID2D1DeviceContext* context) {
            FlyoutVisual background;
            background.dpi = dpi;
            background.colorization = colorization_;
            PaintFlyout(context, background, static_cast<float>(width_),
                        static_cast<float>(height_), text_);
            const float size = static_cast<float>(ScaleDip(kIconDip, dpi));
            for (std::size_t i = 0; i < icons_.size(); ++i) {
                const RECT cell = CellRect(i);
                const D2D1_RECT_F box = D2D1::RectF(
                    static_cast<float>(cell.left), static_cast<float>(cell.top),
                    static_cast<float>(cell.right), static_cast<float>(cell.bottom));
                if (static_cast<int>(i) == hover_) {
                    PaintZoneHighlight(context, box, LineWidth(dpi), false);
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
                    const float x = (box.left + box.right - size) * 0.5f;
                    const float y = (box.top + box.bottom - size) * 0.5f;
                    context->DrawBitmap(bitmap.Get(),
                                        D2D1::RectF(x, y, x + size, y + size), 1.0f,
                                        D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
                }
            }
        });
    } catch (...) {
    }
}

int OverflowWindow::IndexAt(int x, int y) const noexcept {
    for (std::size_t i = 0; i < icons_.size(); ++i) {
        const RECT cell = CellRect(i);
        if (PtInRect(&cell, POINT{x, y})) {
            return static_cast<int>(i);
        }
    }
    return -1;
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
        case WM_TIMER:
            Hide();
            return 0;
        case WM_MOUSELEAVE:
            hover_ = -1;
            SetTimer(window_, kCloseTimerId, kCloseDelayMs, nullptr);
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
                KillTimer(window_, kCloseTimerId);
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
                TrackMouseEvent(&track);
            }
            const int index = IndexAt(x, y);
            if (index != hover_) {
                hover_ = index;
                Redraw();
            }
            if (index >= 0 && handler_) {
                POINT anchor{x, y};
                ClientToScreen(window_, &anchor);
                const std::uint64_t key = icons_[static_cast<std::size_t>(index)].key;
                try {
                    handler_(key, message, anchor);
                } catch (...) {
                }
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
