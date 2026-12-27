#include "ui/maximized_refresh.h"

#include <windows.h>

#include "core/appbar_protocol.h"

namespace seventaskbar {
namespace {

BOOL CALLBACK RefreshIfGap(HWND window, LPARAM) noexcept {
    if (!IsWindowVisible(window) || !IsZoomed(window) || IsIconic(window)) {
        return TRUE;
    }
    RECT client{};
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetClientRect(window, &client) ||
        !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
        return TRUE;
    }
    POINT bottom{0, client.bottom};
    if (ClientToScreen(window, &bottom) &&
        KeepsAutoHideGap(static_cast<int>(bottom.y),
                         static_cast<int>(monitor.rcWork.bottom))) {
        SetWindowPos(window, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER |
                         SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_ASYNCWINDOWPOS);
    }
    return TRUE;
}

}  // namespace

void RefreshMaximizedWindows() noexcept { EnumWindows(&RefreshIfGap, 0); }

}  // namespace seventaskbar
