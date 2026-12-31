#include "ui/layer_window.h"

#include <dwmapi.h>

#include "app_ids.h"

namespace seventaskbar {

LayerWindow::~LayerWindow() {
    if (window_) {
        surface_.Discard();
        DestroyWindow(window_);
    }
}

bool LayerWindow::Create(HINSTANCE instance) noexcept {
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &DefWindowProcW;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kLayerWindowClass;
    RegisterClassExW(&windowClass);  // déjà enregistrée : sans effet
    // « En couches » et « transparente » : les clics vont à la fenêtre du dessous.
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE |
                                  WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT,
                              kLayerWindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                              instance, nullptr);
    if (window_) {
        const BOOL disabled = TRUE;
        DwmSetWindowAttribute(window_, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled,
                              sizeof(disabled));
    }
    return window_ != nullptr;
}

void LayerWindow::Show(const Rect& place, HWND behind,
                       const std::function<void(ID2D1DeviceContext*)>& paint) noexcept {
    if (!window_) {
        return;
    }
    const int width = place.right - place.left;
    const int height = place.bottom - place.top;
    try {
        // Dessinée avant d'être montrée : pas d'image vide.
        surface_.Draw(window_, width, height, paint);
    } catch (...) {
        return;
    }
    visible_ = true;
    SetWindowPos(window_, behind ? behind : HWND_TOPMOST, place.left, place.top, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void LayerWindow::Hide() noexcept {
    if (visible_) {
        visible_ = false;
        ShowWindow(window_, SW_HIDE);
        surface_.Discard();
    }
}

}  // namespace seventaskbar
