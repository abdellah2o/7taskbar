#pragma once

#include <windows.h>

#include <cstdint>

#include "appbar/appbar.h"
#include "render/renderer.h"

namespace seventaskbar {

// La fenêtre de la barre. Elle suppose la barre native déjà masquée.
class BarWindow {
public:
    BarWindow() = default;
    ~BarWindow();
    BarWindow(const BarWindow&) = delete;
    BarWindow& operator=(const BarWindow&) = delete;

    bool Create(HINSTANCE instance) noexcept;
    // Masque la barre native, enregistre l'AppBar et affiche la fenêtre.
    bool Activate() noexcept;
    // Retire l'AppBar puis restaure la barre native. Peut être appelé deux fois.
    void Deactivate() noexcept;

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    void Reposition() noexcept;
    void Redraw() noexcept;
    void RefreshColorization() noexcept;
    void ShowContextMenu(POINT screenPoint) noexcept;
    void OnExplorerRestarted() noexcept;
    void StartEnforcing() noexcept;
    bool IsInStartZone(int x, int y) const noexcept;
    void SetOrbState(bool hover, bool pressed) noexcept;

    HWND window_ = nullptr;
    AppBar appBar_;
    Renderer renderer_;
    UINT taskbarCreatedMessage_ = 0;
    std::uint32_t colorization_ = 0xFF3A6EA5u;
    bool active_ = false;
    bool positioning_ = false;
    bool fullScreenAppOpen_ = false;
    int startupTicksLeft_ = 0;
    bool orbHover_ = false;
    bool orbPressed_ = false;
};

}  // namespace seventaskbar
