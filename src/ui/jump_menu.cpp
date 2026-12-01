#include "ui/jump_menu.h"

#include <windowsx.h>

#include <dwmapi.h>

#include <algorithm>
#include <cmath>

#include "app_ids.h"
#include "core/jump_menu_layout.h"
#include "render/glass.h"
#include "render/surface.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr UINT_PTR kOpenTimerId = 1;
constexpr UINT kOpenFrameMs = 10;
constexpr double kOpenDurationMs = 130.0;
constexpr int kOpenSlideDip = 8;
constexpr std::size_t kMaxLabel = 80;

std::wstring CleanLabel(const std::wstring& text) {
    std::wstring label;
    for (const wchar_t c : text.substr(0, kMaxLabel)) {
        label += c == L'\t' || c == L'\n' || c == L'\r' ? L' ' : c;
    }
    if (text.size() > kMaxLabel) {
        label += L"…";
    }
    return label;
}

class JumpMenuWindow {
public:
    UINT Run(HWND owner, const Rect& button, int barTop,
             const std::vector<JumpMenuEntry>& entries, std::uint32_t colorization);

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    void Redraw() noexcept;
    void Close(UINT choice) noexcept;
    void SetHover(int index) noexcept;
    float Progress() const noexcept;

    HWND window_ = nullptr;
    std::vector<JumpMenuEntry> entries_;
    std::vector<std::wstring> labels_;
    JumpMenuLayout layout_;
    CompositionSurface surface_;
    JumpMenuText text_;
    ComPtr<ID2D1Bitmap1> appIcon_;
    std::uint64_t appIconGeneration_ = 0;
    std::uint32_t colorization_ = 0xFF3A6EA5u;
    ULONGLONG openedAt_ = 0;
    int dpi_ = 96;
    int hover_ = -1;
    bool pressedInside_ = false;
    bool opening_ = true;
    bool done_ = false;
    UINT choice_ = 0;
};

UINT JumpMenuWindow::Run(HWND owner, const Rect& button, int barTop,
                         const std::vector<JumpMenuEntry>& entries,
                         std::uint32_t colorization) {
    if (entries.empty()) {
        return 0;
    }
    entries_ = entries;
    colorization_ = colorization;
    dpi_ = static_cast<int>(GetDpiForWindow(owner));
    if (dpi_ <= 0) {
        dpi_ = 96;
    }
    std::vector<int> widths;
    for (const JumpMenuEntry& entry : entries_) {
        labels_.push_back(CleanLabel(entry.label));
        widths.push_back(static_cast<int>(std::ceil(text_.Measure(labels_.back(), dpi_))));
    }
    layout_ = LayoutJumpMenu(widths, dpi_);

    const RECT buttonRect{button.left, button.top, button.right, button.bottom};
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromRect(&buttonRect, MONITOR_DEFAULTTONEAREST), &monitor)) {
        return 0;
    }
    const Rect screen{monitor.rcMonitor.left, monitor.rcMonitor.top, monitor.rcMonitor.right,
                      monitor.rcMonitor.bottom};
    const JumpMenuOrigin origin =
        PlaceJumpMenu(button, barTop, screen, layout_.width, layout_.height, dpi_);

    const HINSTANCE instance =
        reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner, GWLP_HINSTANCE));
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &JumpMenuWindow::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kJumpMenuWindowClass;
    RegisterClassExW(&windowClass);  // déjà enregistrée : sans effet
    if (!CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOREDIRECTIONBITMAP,
                         kJumpMenuWindowClass, L"", WS_POPUP, origin.x, origin.y,
                         layout_.width, layout_.height, owner, nullptr, instance, this)) {
        return 0;
    }
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUNDSMALL;
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners,
                          sizeof(corners));

    const HWND previous = GetForegroundWindow();
    openedAt_ = GetTickCount64();
    Redraw();
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);
    SetFocus(window_);
    // Tant que le menu est au premier plan, il reçoit tous les clics : un clic
    // ailleurs, même sur la barre, le ferme.
    SetCapture(window_);
    SetTimer(window_, kOpenTimerId, kOpenFrameMs, nullptr);

    MSG message{};
    while (!done_) {
        const BOOL result = GetMessageW(&message, nullptr, 0, 0);
        if (result <= 0) {
            if (result == 0) {
                PostQuitMessage(static_cast<int>(message.wParam));
            }
            break;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    if (window_) {
        if (GetCapture() == window_) {
            ReleaseCapture();
        }
        // Rien n'a pris le premier plan entre-temps : on le rend.
        if (GetForegroundWindow() == window_ && previous && previous != owner &&
            IsWindow(previous)) {
            SetForegroundWindow(previous);
        }
        DestroyWindow(window_);
    }
    return choice_;
}

float JumpMenuWindow::Progress() const noexcept {
    const double elapsed = static_cast<double>(GetTickCount64() - openedAt_);
    return static_cast<float>(std::clamp(elapsed / kOpenDurationMs, 0.0, 1.0));
}

void JumpMenuWindow::Redraw() noexcept {
    if (!window_) {
        return;
    }
    try {
        const float progress = opening_ ? Progress() : 1.0f;
        const float eased = 1.0f - (1.0f - progress) * (1.0f - progress);
        surface_.Draw(window_, layout_.width, layout_.height, [&](ID2D1DeviceContext* context) {
            if (appIconGeneration_ != surface_.generation()) {
                appIcon_.Reset();
                appIconGeneration_ = surface_.generation();
            }
            JumpMenuVisual visual;
            visual.dpi = dpi_;
            visual.colorization = colorization_;
            visual.panel = layout_.panel;
            visual.opacity = eased;
            visual.offset = (1.0f - eased) * static_cast<float>(ScaleDip(kOpenSlideDip, dpi_));
            for (std::size_t i = 0; i < entries_.size(); ++i) {
                const JumpMenuEntry& entry = entries_[i];
                JumpMenuItemVisual item;
                item.bounds = layout_.items[i];
                item.glyph = layout_.glyphs[i];
                item.text = layout_.texts[i];
                item.label = labels_[i];
                item.glyphKind = entry.glyph;
                item.hover = static_cast<int>(i) == hover_;
                if (entry.glyph == JumpGlyph::AppIcon && entry.icon) {
                    if (!appIcon_) {
                        context->CreateBitmap(
                            D2D1::SizeU(entry.icon->width, entry.icon->height),
                            entry.icon->pixels.data(), entry.icon->width * 4,
                            D2D1::BitmapProperties1(
                                D2D1_BITMAP_OPTIONS_NONE,
                                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                                  D2D1_ALPHA_MODE_PREMULTIPLIED)),
                            &appIcon_);
                    }
                    item.appIcon = appIcon_.Get();
                }
                visual.items.push_back(std::move(item));
            }
            PaintJumpMenu(context, visual, static_cast<float>(layout_.width),
                          static_cast<float>(layout_.height), text_);
        });
    } catch (...) {
    }
}

void JumpMenuWindow::Close(UINT choice) noexcept {
    if (!done_) {
        choice_ = choice;
        done_ = true;
        PostMessageW(window_, WM_NULL, 0, 0);  // réveille la boucle
    }
}

void JumpMenuWindow::SetHover(int index) noexcept {
    if (index != hover_) {
        hover_ = index;
        Redraw();
    }
}

LRESULT CALLBACK JumpMenuWindow::WindowProc(HWND window, UINT message, WPARAM wParam,
                                            LPARAM lParam) noexcept {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<JumpMenuWindow*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self =
        reinterpret_cast<JumpMenuWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->HandleMessage(message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT JumpMenuWindow::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    switch (message) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                Close(0);
            }
            return 0;
        case WM_CANCELMODE:
            Close(0);
            return 0;
        case WM_CAPTURECHANGED:
            if (reinterpret_cast<HWND>(lParam) != window_) {
                Close(0);
            }
            return 0;
        case WM_TIMER:
            if (wParam == kOpenTimerId) {
                if (Progress() >= 1.0f) {
                    KillTimer(window_, kOpenTimerId);
                    opening_ = false;
                    // Le flou seulement une fois le menu opaque : pendant le fondu,
                    // il dessinerait d'abord une forme floue vide.
                    EnableBlurBehind(window_);
                }
                Redraw();
            }
            return 0;
        case WM_MOUSEMOVE:
            SetHover(JumpMenuItemAt(layout_, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)));
            return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDBLCLK: {
            const int x = GET_X_LPARAM(lParam);
            const int y = GET_Y_LPARAM(lParam);
            if (x < 0 || y < 0 || x >= layout_.width || y >= layout_.height) {
                Close(0);  // clic ailleurs
            } else {
                pressedInside_ = true;
                SetHover(JumpMenuItemAt(layout_, x, y));
            }
            return 0;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONUP: {
            if (!pressedInside_) {
                return 0;
            }
            pressedInside_ = false;
            const int index = JumpMenuItemAt(layout_, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (index >= 0) {
                Close(entries_[static_cast<std::size_t>(index)].id);
            }
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            const int count = static_cast<int>(entries_.size());
            switch (wParam) {
                case VK_ESCAPE:
                case VK_MENU:
                case VK_F10:
                    Close(0);
                    break;
                case VK_UP:
                    SetHover(StepJumpMenu(hover_, -1, count));
                    break;
                case VK_DOWN:
                case VK_TAB:
                    SetHover(StepJumpMenu(hover_, GetKeyState(VK_SHIFT) < 0 &&
                                                          wParam == VK_TAB
                                                      ? -1
                                                      : 1,
                                          count));
                    break;
                case VK_HOME:
                    SetHover(count > 0 ? 0 : -1);
                    break;
                case VK_END:
                    SetHover(count - 1);
                    break;
                case VK_RETURN:
                case VK_SPACE:
                    if (hover_ >= 0) {
                        Close(entries_[static_cast<std::size_t>(hover_)].id);
                    }
                    break;
                default:
                    break;
            }
            return 0;
        }
        case WM_PAINT:
            ValidateRect(window_, nullptr);
            Redraw();
            return 0;
        case WM_NCDESTROY: {
            const HWND window = window_;
            surface_.Discard();
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            window_ = nullptr;
            done_ = true;
            return DefWindowProcW(window, message, wParam, lParam);
        }
        default:
            break;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

}  // namespace

UINT ShowJumpMenu(HWND owner, const Rect& button, int barTop,
                  const std::vector<JumpMenuEntry>& entries,
                  std::uint32_t colorization) noexcept {
    try {
        JumpMenuWindow menu;
        return menu.Run(owner, button, barTop, entries, colorization);
    } catch (...) {
        return 0;
    }
}

}  // namespace seventaskbar
