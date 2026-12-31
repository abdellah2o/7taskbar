#pragma once

#include <windows.h>

#include <functional>

#include "core/geometry.h"
#include "render/surface.h"

namespace seventaskbar {

// Fenêtre décorative, toujours traversée par la souris : l'ombre d'une fenêtre, une bulle.
class LayerWindow {
public:
    LayerWindow() = default;
    ~LayerWindow();
    LayerWindow(const LayerWindow&) = delete;
    LayerWindow& operator=(const LayerWindow&) = delete;

    bool Create(HINSTANCE instance) noexcept;
    // `place` en pixels d'écran ; juste derrière `behind`, ou tout devant sans elle.
    void Show(const Rect& place, HWND behind,
              const std::function<void(ID2D1DeviceContext*)>& paint) noexcept;
    void Hide() noexcept;
    HWND window() const noexcept { return window_; }

private:
    HWND window_ = nullptr;
    CompositionSurface surface_;
    bool visible_ = false;
};

}  // namespace seventaskbar
