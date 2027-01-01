#include "ui/thumbnail_flyout.h"

#include <windowsx.h>

#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "app_ids.h"
#include "core/layout.h"
#include "core/wallpaper_layout.h"
#include "render/glass.h"
#include "render/metrics.h"
#include "shell/screen_capture.h"
#include "shell/window_actions.h"

namespace seventaskbar {
namespace {

constexpr UINT_PTR kIntentTimerId = 1;
constexpr UINT_PTR kAnimationTimerId = 2;
constexpr UINT_PTR kNativeMenuTimerId = 3;
constexpr UINT kNativeMenuIntervalMs = 40;
constexpr float kOpenAnimationMs = 160.0f;
constexpr int kOpenSlideDip = 10;
constexpr int kGapAboveBarDip = 1;

std::int64_t Now() noexcept { return static_cast<std::int64_t>(GetTickCount64()); }

std::wstring Title(HWND window) {
    // Lit le titre sans envoyer de message à une application peut-être bloquée.
    wchar_t title[256] = {};
    const int length =
        InternalGetWindowText(window, title, static_cast<int>(std::size(title)));
    return std::wstring(title, static_cast<std::size_t>(std::max(0, length)));
}

ThumbnailMetrics Metrics(int dpi) noexcept {
    const ThumbnailMetrics dip;
    return {ScaleDip(dip.maxWidth, dpi),    ScaleDip(dip.maxHeight, dpi),
            ScaleDip(dip.minWidth, dpi),    ScaleDip(dip.titleHeight, dpi),
            ScaleDip(dip.padding, dpi),     ScaleDip(dip.margin, dpi),
            ScaleDip(dip.closeSize, dpi)};
}

bool Contains(const Rect& r, int x, int y) noexcept {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

}  // namespace

ThumbnailFlyout::~ThumbnailFlyout() {
    items_.clear();
    if (window_) {
        DestroyWindow(window_);
    }
}

bool ThumbnailFlyout::Create(HINSTANCE instance, SourceProvider provider) noexcept {
    try {
        provider_ = std::move(provider);
    } catch (...) {
        return false;
    }
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &ThumbnailFlyout::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kFlyoutWindowClass;
    RegisterClassExW(&windowClass);
    window_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP,
        kFlyoutWindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
    if (!window_) {
        return false;
    }
    // Coins arrondis par le système ; notre animation remplace la sienne.
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUNDSMALL;
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners,
                          sizeof(corners));
    const BOOL disabled = TRUE;
    DwmSetWindowAttribute(window_, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled,
                          sizeof(disabled));
    // Le panneau peut-il être retiré des captures ? Il ne l'est que pendant la
    // sienne (CaptureBehind) : il reste visible dans celles de l'utilisateur.
    excludedFromCapture_ = SetWindowDisplayAffinity(window_, WDA_EXCLUDEFROMCAPTURE) != FALSE;
    SetWindowDisplayAffinity(window_, WDA_NONE);
    peek_.Create(instance);  // sans lui, les miniatures restent utilisables
    return true;
}

void ThumbnailFlyout::SetStyle(const FlyoutStyle& style) noexcept {
    try {
        style_ = style;
    } catch (...) {
        return;
    }
    // Sans capture possible, flou de Windows : le fond d'écran gardé par la barre
    // ne couvre que sa bande.
    const bool systemBlur = style_.computedBlur && !excludedFromCapture_;
    if (window_ && (systemBlur != systemBlur_ || !styled_)) {
        styled_ = true;
        systemBlur_ = systemBlur;
        if (systemBlur) {
            EnableBlurBehind(window_);
        } else {
            DisableBlurBehind(window_);
        }
    }
    if (!style_.peek) {
        peekIntent_.Dismiss();
        UpdatePeek();
    }
    if (button_ != 0) {
        Redraw();
    }
}

void ThumbnailFlyout::Hover(std::uint64_t button) noexcept {
    if (!window_ || (!style_.enabled && intent_.shown() == 0)) {
        return;
    }
    pointed_ = button;
    intent_.Point(button, mouseInside_, Now());
    ArmTimers();
}

bool ThumbnailFlyout::ShowNow(std::uint64_t button) noexcept {
    if (!window_ || !style_.enabled || !Open(button)) {
        return false;
    }
    intent_.ShowNow(button);
    ArmTimers();
    return true;
}

void ThumbnailFlyout::Dismiss(std::uint64_t button) noexcept {
    intent_.Dismiss(button);
    Close();
    ArmTimers();
}

// Un seul minuteur, réglé sur la plus proche des deux échéances.
void ThumbnailFlyout::ArmTimers() noexcept {
    if (!window_) {
        return;
    }
    std::optional<std::int64_t> next = intent_.deadline();
    const std::optional<std::int64_t> peek = peekIntent_.deadline();
    if (peek && (!next || *peek < *next)) {
        next = peek;
    }
    if (next) {
        const std::int64_t wait = std::max<std::int64_t>(USER_TIMER_MINIMUM, *next - Now());
        SetTimer(window_, kIntentTimerId, static_cast<UINT>(wait), nullptr);
    } else {
        KillTimer(window_, kIntentTimerId);
    }
}

void ThumbnailFlyout::OnDeadline() noexcept {
    const std::int64_t now = Now();
    if (intent_.Tick(now)) {
        OnIntentChanged();
    }
    if (peekIntent_.Tick(now)) {
        UpdatePeek();
    }
    ArmTimers();
}

void ThumbnailFlyout::OnIntentChanged() noexcept {
    if (intent_.shown() == 0) {
        Close();
    } else if (!Open(intent_.shown())) {
        intent_.Dismiss(intent_.shown());
        Close();
    }
}

void ThumbnailFlyout::CaptureBehind(const Rect& screen, int slide) noexcept {
    behind_.reset();
    if (!excludedFromCapture_ || !style_.computedBlur) {
        return;
    }
    // La zone du panneau, sa course de glissement et de quoi nourrir le flou,
    // sans descendre sur la barre.
    const int margin = 3 * static_cast<int>(std::ceil(style_.blurSigma));
    const Rect& panel = layout_.panel;
    const Rect area = Intersect({panel.left - margin, panel.top - margin, panel.right + margin,
                                 std::min(panel.bottom + slide + margin, source_.barTop)},
                                screen);
    // Déjà affiché (passage d'un bouton à l'autre) : retiré des captures le
    // temps que le compositeur ait redessiné l'écran sans lui.
    const bool shown = IsWindowVisible(window_) != FALSE;
    if (shown) {
        SetWindowDisplayAffinity(window_, WDA_EXCLUDEFROMCAPTURE);
        DwmFlush();
    }
    try {
        if (std::optional<WallpaperStrip> strip = CaptureScreen(area)) {
            behind_ = std::make_shared<const WallpaperStrip>(std::move(*strip));
        }
    } catch (...) {
    }
    if (shown) {
        SetWindowDisplayAffinity(window_, WDA_NONE);
    }
}

bool ThumbnailFlyout::Open(std::uint64_t button) noexcept {
    if (busy_) {
        return false;
    }
    busy_ = true;
    bool opened = false;
    try {
        std::optional<FlyoutSource> source = provider_(button);
        if (source && !source->windows.empty()) {
            const bool wasHidden = button_ == 0;
            peekIntent_.Dismiss();
            UpdatePeek();
            items_.clear();
            std::vector<Size> sizes;
            for (const HWND window : source->windows) {
                Item item{window, Title(window), DwmThumbnail(window_, window)};
                sizes.push_back(item.thumbnail.SourceSize());
                items_.push_back(std::move(item));
            }
            // Le DPI est celui de l'écran où le panneau va apparaître.
            const POINT anchor{source->anchorX, source->barTop};
            MONITORINFO monitor{};
            monitor.cbSize = sizeof(monitor);
            if (GetMonitorInfoW(MonitorFromPoint(anchor, MONITOR_DEFAULTTOPRIMARY),
                                &monitor)) {
                const int dpi = static_cast<int>(GetDpiForWindow(window_));
                const Rect screen{monitor.rcMonitor.left, monitor.rcMonitor.top,
                                  monitor.rcMonitor.right, monitor.rcMonitor.bottom};
                std::optional<ThumbnailLayout> layout = LayoutThumbnails(
                    sizes, Metrics(dpi), source->anchorX,
                    source->barTop - ScaleDip(kGapAboveBarDip, dpi), screen);
                if (layout) {
                    layout_ = std::move(*layout);
                    source_ = std::move(*source);
                    button_ = button;
                    hoverItem_ = -1;
                    hoverClose_ = false;
                    if (wasHidden) {
                        openedAt_ = GetTickCount64();
                        opening_ = 0.0f;
                        SetTimer(window_, kAnimationTimerId, 15, nullptr);
                        nativeMenu_.Start();
                        SetTimer(window_, kNativeMenuTimerId, kNativeMenuIntervalMs, nullptr);
                    }
                    const int slide = static_cast<int>(std::lround(
                        (1.0f - opening_) * static_cast<float>(ScaleDip(kOpenSlideDip, dpi))));
                    const Rect& panel = layout_.panel;
                    CaptureBehind(screen, ScaleDip(kOpenSlideDip, dpi));
                    SetWindowPos(window_, HWND_TOPMOST, panel.left, panel.top + slide,
                                 panel.right - panel.left, panel.bottom - panel.top,
                                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
                    Redraw();
                    UpdateThumbnails();
                    opened = true;
                }
            }
        }
    } catch (...) {
        opened = false;
    }
    busy_ = false;
    if (!opened) {
        Close();
    }
    return opened;
}

void ThumbnailFlyout::Close() noexcept {
    behind_.reset();
    peekIntent_.Dismiss();
    UpdatePeek();
    if (window_) {
        KillTimer(window_, kAnimationTimerId);
        KillTimer(window_, kNativeMenuTimerId);
        ShowWindow(window_, SW_HIDE);
    }
    items_.clear();
    button_ = 0;
    hoverItem_ = -1;
    mouseInside_ = false;
}

void ThumbnailFlyout::Sync() noexcept {
    if (button_ == 0 || busy_) {
        return;
    }
    try {
        const std::optional<FlyoutSource> source = provider_(button_);
        if (!source || source->windows.empty()) {
            Dismiss();
            return;
        }
        if (source->windows != source_.windows || source->anchorX != source_.anchorX ||
            source->barTop != source_.barTop) {
            if (!Open(button_)) {
                Dismiss();
            }
            return;
        }
        bool changed = source->active != source_.active;
        source_.active = source->active;
        source_.allWindows = source->allWindows;
        for (Item& item : items_) {
            std::wstring title = Title(item.window);
            if (title != item.title) {
                item.title = std::move(title);
                changed = true;
            }
        }
        if (changed) {
            Redraw();
        }
    } catch (...) {
    }
}

void ThumbnailFlyout::Animate() noexcept {
    opening_ = std::min(
        1.0f, static_cast<float>(GetTickCount64() - openedAt_) / kOpenAnimationMs);
    // Départ rapide puis freinage.
    const float eased = 1.0f - (1.0f - opening_) * (1.0f - opening_);
    const int dpi = static_cast<int>(GetDpiForWindow(window_));
    const int slide = static_cast<int>(std::lround(
        (1.0f - eased) * static_cast<float>(ScaleDip(kOpenSlideDip, dpi))));
    SetWindowPos(window_, nullptr, layout_.panel.left, layout_.panel.top + slide, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    Redraw();
    UpdateThumbnails();
    if (opening_ >= 1.0f) {
        KillTimer(window_, kAnimationTimerId);
    }
}

void ThumbnailFlyout::UpdateThumbnails() noexcept {
    for (std::size_t i = 0; i < items_.size() && i < layout_.cells.size(); ++i) {
        items_[i].thumbnail.Show(layout_.cells[i].image, opening_);
    }
}

void ThumbnailFlyout::Redraw() noexcept {
    if (!window_ || button_ == 0) {
        return;
    }
    try {
        FlyoutVisual visual;
        visual.dpi = static_cast<int>(GetDpiForWindow(window_));
        visual.colorization = style_.colorization;
        visual.strength = style_.strength;
        for (std::size_t i = 0; i < items_.size() && i < layout_.cells.size(); ++i) {
            const bool hover = static_cast<int>(i) == hoverItem_;
            visual.items.push_back({layout_.cells[i], items_[i].title,
                                    items_[i].window == source_.active, hover,
                                    hover && hoverClose_});
        }
        const int width = layout_.panel.right - layout_.panel.left;
        const int height = layout_.panel.bottom - layout_.panel.top;
        RECT screen{};
        GetWindowRect(window_, &screen);  // position réelle, glissement compris
        surface_.Draw(window_, width, height, [&](ID2D1DeviceContext* context) {
            const WallpaperStrip* behind = behind_.get();
            if (style_.computedBlur && behind) {
                visual.backdrop = backdrop_.Get(context, surface_.generation(), behind,
                                                style_.blurSigma, screen.left, screen.top,
                                                width, height);
            }
            PaintFlyout(context, visual, static_cast<float>(width),
                        static_cast<float>(height), text_);
        });
    } catch (...) {
    }
}

int ThumbnailFlyout::ItemAt(int x, int y) const noexcept {
    for (std::size_t i = 0; i < layout_.cells.size() && i < items_.size(); ++i) {
        if (Contains(layout_.cells[i].cell, x, y)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void ThumbnailFlyout::UpdatePeek() noexcept {
    const std::uint64_t key = style_.peek ? peekIntent_.shown() : 0;
    const HWND wanted = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(key));
    if (wanted == peeked_) {
        return;
    }
    peeked_ = wanted;
    if (wanted) {
        peek_.Show(wanted, source_.allWindows, window_);
    } else {
        peek_.Hide();
    }
}

void ThumbnailFlyout::OnMouseMove(int x, int y) noexcept {
    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
    TrackMouseEvent(&track);
    if (!mouseInside_) {
        mouseInside_ = true;
        intent_.Point(pointed_, true, Now());
    }
    const int item = ItemAt(x, y);
    const bool close =
        item >= 0 && Contains(layout_.cells[static_cast<std::size_t>(item)].close, x, y);
    if (item != hoverItem_ || close != hoverClose_) {
        hoverItem_ = item;
        hoverClose_ = close;
        Redraw();
    }
    // Pas d'aperçu quand on vise le bouton de fermeture.
    const std::uint64_t target =
        item >= 0 && !close
            ? static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(
                  items_[static_cast<std::size_t>(item)].window))
            : 0;
    peekIntent_.Point(target, false, Now());
    ArmTimers();
}

void ThumbnailFlyout::OnMouseLeave() noexcept {
    mouseInside_ = false;
    hoverItem_ = -1;
    hoverClose_ = false;
    peekIntent_.Point(0, false, Now());
    pointed_ = 0;
    intent_.Point(0, false, Now());
    ArmTimers();
    Redraw();
}

void ThumbnailFlyout::OnClick(int x, int y, bool middle) noexcept {
    const int index = ItemAt(x, y);
    if (index < 0) {
        return;
    }
    const HWND target = items_[static_cast<std::size_t>(index)].window;
    const bool close =
        middle || Contains(layout_.cells[static_cast<std::size_t>(index)].close, x, y);
    if (close) {
        peekIntent_.Dismiss();
        UpdatePeek();
        CloseTaskWindow(target);  // la barre resynchronise ensuite le panneau
    } else {
        Dismiss(pointed_);
        ClickTaskWindow(target, false);
    }
}

// Diagnostic en lecture seule pour les essais.
LRESULT ThumbnailFlyout::HandleQuery(UINT message, std::size_t index) noexcept {
    if (message == kQueryFlyoutCountMessage) {
        return button_ == 0 ? 0 : static_cast<LRESULT>(items_.size());
    }
    if (button_ == 0 || index >= items_.size() || index >= layout_.cells.size()) {
        return 0;
    }
    if (message == kQueryFlyoutWindowMessage) {
        return reinterpret_cast<LRESULT>(items_[index].window);
    }
    const Rect& r = message == kQueryFlyoutImageMessage ? layout_.cells[index].image
                                                        : layout_.cells[index].close;
    return MAKELRESULT(layout_.panel.left + (r.left + r.right) / 2,
                       layout_.panel.top + (r.top + r.bottom) / 2);
}

LRESULT CALLBACK ThumbnailFlyout::WindowProc(HWND window, UINT message, WPARAM wParam,
                                             LPARAM lParam) noexcept {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<ThumbnailFlyout*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self =
        reinterpret_cast<ThumbnailFlyout*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->HandleMessage(message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT ThumbnailFlyout::HandleMessage(UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept {
    switch (message) {
        case kQueryFlyoutCountMessage:
        case kQueryFlyoutWindowMessage:
        case kQueryFlyoutImageMessage:
        case kQueryFlyoutCloseMessage:
            return HandleQuery(message, static_cast<std::size_t>(wParam));
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_TIMER:
            if (wParam == kIntentTimerId) {
                OnDeadline();
            } else if (wParam == kAnimationTimerId) {
                Animate();
            } else if (wParam == kNativeMenuTimerId && nativeMenu_.Opened()) {
                Dismiss(pointed_);  // un menu de Windows vient de s'ouvrir
            }
            return 0;
        case WM_MOUSEMOVE:
            OnMouseMove(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;
        case WM_MOUSELEAVE:
            OnMouseLeave();
            return 0;
        case WM_LBUTTONUP:
            OnClick(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), false);
            return 0;
        case WM_MBUTTONUP:
            OnClick(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), true);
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
