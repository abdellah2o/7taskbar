#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

#include "core/overflow_layout.h"
#include "render/surface.h"
#include "shell/native_surface.h"
#include "tray/tray_host.h"

namespace seventaskbar {

// Le panneau des icônes cachées, au-dessus de la flèche, façon Windows 7 : cadre
// de verre et panneau clair comme le menu des boutons, les icônes en grille, et
// en bas l'icône qui fait remonter la barre de Windows. Il reste ouvert pendant
// qu'on se sert des icônes (menus compris) : seuls un clic sur la flèche ou en
// dehors de lui, ou un menu de Windows qui s'ouvre, le ferment.
class OverflowWindow {
public:
    // Clé passée au gestionnaire pour l'icône « barre de Windows ».
    static constexpr std::uint64_t kNativeBarKey = std::numeric_limits<std::uint64_t>::max();

    // `message` : évènement de souris sur l'icône `key`, au point d'écran donné.
    using MouseHandler = std::function<void(std::uint64_t key, UINT message, POINT)>;

    OverflowWindow() = default;
    ~OverflowWindow();
    OverflowWindow(const OverflowWindow&) = delete;
    OverflowWindow& operator=(const OverflowWindow&) = delete;

    bool Create(HINSTANCE instance, MouseHandler handler) noexcept;
    // Appelé quand le panneau s'ouvre ou se ferme (y compris par un clic dehors).
    void SetVisibilityHandler(std::function<void()> handler) noexcept {
        visibilityHandler_ = std::move(handler);
    }
    // `anchor` : la flèche à l'écran ; `barTop` : le haut de la barre.
    void Show(const std::vector<TrayHost::Icon>& icons, const RECT& anchor, int barTop,
              std::uint32_t colorization) noexcept;
    void Hide() noexcept;
    bool visible() const noexcept { return visible_; }

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    void Redraw() noexcept;

    HWND window_ = nullptr;
    MouseHandler handler_;
    std::function<void()> visibilityHandler_;
    void NotifyVisibility() noexcept;
    CompositionSurface surface_;
    std::vector<TrayHost::Icon> icons_;
    OverflowLayout layout_;
    std::uint32_t colorization_ = 0xFF3A6EA5u;
    int dpi_ = 96;
    int hover_ = -1;  // indice d'icône, kOverflowNativeHit, ou -1
    bool pressed_ = false;
    bool visible_ = false;
    RECT anchor_{};           // la flèche : un clic dessus est traité par la barre
    bool buttonsDown_ = false;  // état précédent des boutons de la souris
    NativeMenuWatch nativeMenu_;
};

}  // namespace seventaskbar
