#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <vector>

#include "render/flyout_paint.h"
#include "render/surface.h"
#include "tray/tray_host.h"

namespace seventaskbar {

// La fenêtre des icônes masquées : une petite grille de verre au-dessus de la
// flèche. Elle se ferme quand la souris la quitte.
class OverflowWindow {
public:
    // `message` : évènement de souris sur l'icône `key`, au point d'écran donné.
    using MouseHandler = std::function<void(std::uint64_t key, UINT message, POINT)>;

    OverflowWindow() = default;
    ~OverflowWindow();
    OverflowWindow(const OverflowWindow&) = delete;
    OverflowWindow& operator=(const OverflowWindow&) = delete;

    bool Create(HINSTANCE instance, MouseHandler handler) noexcept;
    void Show(const std::vector<TrayHost::Icon>& icons, POINT anchor,
              std::uint32_t colorization) noexcept;
    void Hide() noexcept;
    bool visible() const noexcept { return visible_; }

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    void Redraw() noexcept;
    int IndexAt(int x, int y) const noexcept;
    RECT CellRect(std::size_t index) const noexcept;

    HWND window_ = nullptr;
    MouseHandler handler_;
    CompositionSurface surface_;
    GlowText text_;
    std::vector<TrayHost::Icon> icons_;
    std::uint32_t colorization_ = 0xFF3A6EA5u;
    int hover_ = -1;
    int width_ = 0;
    int height_ = 0;
    bool visible_ = false;
};

}  // namespace seventaskbar
