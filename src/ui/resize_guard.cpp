#include "ui/resize_guard.h"

#include <dwmapi.h>

#include <utility>

#include "core/resize_clamp.h"

namespace seventaskbar {
namespace {

// Les évènements n'ont pas de paramètre libre : une seule instance à la fois.
ResizeGuard* activeGuard = nullptr;

Rect FromWin32(const RECT& r) noexcept { return {r.left, r.top, r.right, r.bottom}; }

}  // namespace

bool ResizeGuard::Start(BarProvider bar) noexcept {
    Stop();
    if (activeGuard) {
        return false;
    }
    try {
        bar_ = std::move(bar);
    } catch (...) {
        return false;
    }
    hook_ = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, nullptr,
                            &ResizeGuard::OnEvent, 0, 0,
                            WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    if (!hook_) {
        return false;
    }
    activeGuard = this;
    return true;
}

void ResizeGuard::Stop() noexcept {
    if (hook_) {
        UnhookWinEvent(hook_);
        hook_ = nullptr;
    }
    if (activeGuard == this) {
        activeGuard = nullptr;
    }
    tracked_ = nullptr;
}

void CALLBACK ResizeGuard::OnEvent(HWINEVENTHOOK, DWORD event, HWND window, LONG object,
                                   LONG child, DWORD, DWORD) noexcept {
    ResizeGuard* self = activeGuard;
    if (!self || object != OBJID_WINDOW || child != CHILDID_SELF || !window) {
        return;
    }
    if (event == EVENT_SYSTEM_MOVESIZESTART) {
        if (GetWindowRect(window, &self->start_)) {
            self->tracked_ = window;
        }
    } else if (event == EVENT_SYSTEM_MOVESIZEEND) {
        if (window == self->tracked_) {
            self->OnMoveSizeEnd(window);
        }
        self->tracked_ = nullptr;
    }
}

void ResizeGuard::OnMoveSizeEnd(HWND window) noexcept {
    if (!IsWindow(window) || !IsWindowVisible(window) || IsZoomed(window) || IsIconic(window)) {
        return;
    }
    int barTop = 0;
    HMONITOR barMonitor = nullptr;
    try {
        if (!bar_ || !bar_(barTop, barMonitor)) {
            return;
        }
    } catch (...) {
        return;
    }
    // La barre n'occupe que son écran : ailleurs, rien à corriger.
    if (MonitorFromWindow(window, MONITOR_DEFAULTTONULL) != barMonitor) {
        return;
    }
    RECT end{};
    RECT frame{};
    if (!GetWindowRect(window, &end)) {
        return;
    }
    // Cadre visible : sans les bordures invisibles de Windows 10 et 11, qui
    // peuvent passer sous la barre sans rien cacher.
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame,
                                     sizeof(frame)))) {
        frame = end;
    }
    const std::optional<Rect> clamped =
        ClampBottomResize(FromWin32(start_), FromWin32(end), FromWin32(frame), barTop);
    if (!clamped) {
        return;
    }
    SetWindowPos(window, nullptr, clamped->left, clamped->top, clamped->right - clamped->left,
                 clamped->bottom - clamped->top,
                 SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
}

}  // namespace seventaskbar
