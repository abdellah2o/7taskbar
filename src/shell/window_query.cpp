#include "shell/window_query.h"

#include <dwmapi.h>

#include <algorithm>

#include "app_ids.h"
#include "core/tasks.h"

namespace seventaskbar {
namespace {

struct EnumContext {
    std::vector<HWND> windows;
    bool failed = false;
};

BOOL CALLBACK CollectWindow(HWND window, LPARAM parameter) noexcept {
    auto* context = reinterpret_cast<EnumContext*>(parameter);
    try {
        context->windows.push_back(window);
    } catch (...) {
        context->failed = true;
        return FALSE;
    }
    return TRUE;
}

}  // namespace

WindowEnumerator::WindowEnumerator() noexcept {
    // En cas d'échec, seul DWMWA_CLOAKED écarte les autres bureaux virtuels.
    CoCreateInstance(CLSID_VirtualDesktopManager, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(&desktops_));
}

bool WindowEnumerator::IsEligible(HWND window) const noexcept {
    WindowTraits traits;
    traits.visible = IsWindowVisible(window) != FALSE;
    if (!traits.visible || GetPropW(window, kNotTaskProperty)) {
        return false;
    }
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    traits.toolWindow = (style & WS_EX_TOOLWINDOW) != 0;
    traits.appWindow = (style & WS_EX_APPWINDOW) != 0;
    traits.noActivate = (style & WS_EX_NOACTIVATE) != 0;
    traits.hasOwner = GetWindow(window, GW_OWNER) != nullptr;

    DWORD cloaked = 0;
    traits.cloaked = SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked,
                                                     sizeof(cloaked))) &&
                     cloaked != 0;
    if (!IsTaskbarWindow(traits)) {
        return false;
    }
    // Appel inter-processus : seulement pour les candidates restantes.
    BOOL onCurrent = TRUE;
    if (desktops_ &&
        SUCCEEDED(desktops_->IsWindowOnCurrentVirtualDesktop(window, &onCurrent))) {
        traits.onCurrentDesktop = onCurrent != FALSE;
    }
    return IsTaskbarWindow(traits);
}

std::vector<HWND> WindowEnumerator::TaskbarWindows() const {
    EnumContext context;
    EnumWindows(&CollectWindow, reinterpret_cast<LPARAM>(&context));
    std::vector<HWND> result;
    if (context.failed) {
        return result;
    }
    // EnumWindows va de l'avant vers l'arrière.
    for (auto it = context.windows.rbegin(); it != context.windows.rend(); ++it) {
        if (IsEligible(*it)) {
            result.push_back(*it);
        }
    }
    return result;
}

HWND ActiveTaskWindow(HWND foreground, const std::vector<HWND>& tasks) noexcept {
    // La limite protège contre une chaîne de propriétaires anormale.
    HWND window = foreground;
    for (int depth = 0; window && depth < 16; ++depth) {
        if (std::find(tasks.begin(), tasks.end(), window) != tasks.end()) {
            return window;
        }
        window = GetWindow(window, GW_OWNER);
    }
    return nullptr;
}

}  // namespace seventaskbar
