#include "appbar/appbar.h"

#include <shellapi.h>

#include "appbar/native_taskbar.h"

namespace seventaskbar {
namespace {

APPBARDATA MakeData(HWND window) noexcept {
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = window;
    data.uEdge = ABE_BOTTOM;
    return data;
}

RECT ToWin32(const Rect& r) noexcept { return {r.left, r.top, r.right, r.bottom}; }
Rect FromWin32(const RECT& r) noexcept { return {r.left, r.top, r.right, r.bottom}; }

}  // namespace

bool AppBar::Register(HWND window, UINT callbackMessage) noexcept {
    Unregister();
    const native_taskbar::DirectShellCall direct;
    APPBARDATA data = MakeData(window);
    data.uCallbackMessage = callbackMessage;
    if (!SHAppBarMessage(ABM_NEW, &data)) {
        return false;
    }
    window_ = window;
    return true;
}

void AppBar::Unregister() noexcept {
    if (window_) {
        const native_taskbar::DirectShellCall direct;
        APPBARDATA data = MakeData(window_);
        SHAppBarMessage(ABM_REMOVE, &data);
        window_ = nullptr;
    }
}

Rect AppBar::Reserve(const Rect& monitor, int height) noexcept {
    const Rect proposed = FitBottomBar(monitor, height);
    if (!window_) {
        return proposed;
    }
    const native_taskbar::DirectShellCall direct;
    APPBARDATA data = MakeData(window_);
    data.rc = ToWin32(proposed);
    SHAppBarMessage(ABM_QUERYPOS, &data);
    data.rc = ToWin32(FitBottomBar(FromWin32(data.rc), height));
    SHAppBarMessage(ABM_SETPOS, &data);
    return FromWin32(data.rc);
}

void AppBar::NotifyActivate() noexcept {
    if (window_) {
        const native_taskbar::DirectShellCall direct;
        APPBARDATA data = MakeData(window_);
        SHAppBarMessage(ABM_ACTIVATE, &data);
    }
}

void AppBar::NotifyPositionChanged() noexcept {
    if (window_) {
        const native_taskbar::DirectShellCall direct;
        APPBARDATA data = MakeData(window_);
        SHAppBarMessage(ABM_WINDOWPOSCHANGED, &data);
    }
}

}  // namespace seventaskbar
