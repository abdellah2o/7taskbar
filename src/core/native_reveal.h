#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "core/geometry.h"

namespace seventaskbar {

// La barre de Windows et ses menus, reconnus par leur programme et leur classe
// (relevé : docs/native-taskbar.md).
enum class NativeSurface {
    None,
    Bar,      // la barre elle-même
    QuickSettings,  // réglages rapides : réseau, son, batterie (Win+A)
    Notifications,  // calendrier et notifications (Win+N)
    Menu,     // un autre menu de Windows : icônes cachées, clic droit
    AppMenu,  // le menu d'une icône d'application
};

// Un panneau ou un menu de Windows, sans compter ceux des applications.
constexpr bool IsNativeMenu(NativeSurface surface) noexcept {
    return surface == NativeSurface::QuickSettings || surface == NativeSurface::Notifications ||
           surface == NativeSurface::Menu;
}

constexpr bool SameProgram(std::wstring_view a, std::wstring_view b) noexcept {
    const auto lower = [](wchar_t c) {
        return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + (L'a' - L'A')) : c;
    };
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lower(a[i]) != lower(b[i])) {
            return false;
        }
    }
    return true;
}

// Pendant ce temps, la barre de Windows doit être retenue : la souris la quitte pour le
// menu, et Windows la rentrerait. Quand elle a elle-même le premier plan, il la laisse.
constexpr bool NeedsHold(NativeSurface surface) noexcept {
    return IsNativeMenu(surface) || surface == NativeSurface::AppMenu;
}

// `program` : nom du fichier, sans dossier.
constexpr NativeSurface ClassifyNative(std::wstring_view program,
                                       std::wstring_view windowClass) noexcept {
    // Ces deux programmes ne font qu'afficher des panneaux de Windows.
    if (SameProgram(program, L"ShellHost.exe")) {
        return NativeSurface::QuickSettings;
    }
    if (SameProgram(program, L"ShellExperienceHost.exe")) {
        return windowClass == L"ControlCenterWindow" ? NativeSurface::QuickSettings
                                                     : NativeSurface::Notifications;
    }
    if (SameProgram(program, L"explorer.exe")) {
        // L'Explorateur ouvre aussi ses fenêtres de dossiers : ici, la classe compte.
        if (windowClass == L"Shell_TrayWnd" || windowClass == L"Shell_SecondaryTrayWnd") {
            return NativeSurface::Bar;
        }
        if (windowClass == L"TopLevelWindowForOverflowXamlIsland" ||
            windowClass == L"NotifyIconOverflowWindow" ||
            windowClass == L"Xaml_WindowedPopupClass" || windowClass == L"#32768") {
            return NativeSurface::Menu;
        }
        return NativeSurface::None;
    }
    return windowClass == L"#32768" ? NativeSurface::AppMenu : NativeSurface::None;
}

// Où est le premier plan, pendant que la barre de Windows est remontée.
enum class RevealFocus {
    Native,   // la barre ou l'un de ses menus
    Outside,  // une autre application
    Unknown,  // nulle part, ou une fenêtre invisible : entre deux fenêtres
};

// Décide quand remasquer la barre de Windows remontée à la demande. Les temps sont en
// millisecondes sur une horloge croissante quelconque.
//
// - elle n'a jamais pris le premier plan : au bout de `grace` ;
// - une autre application l'a pris : au bout de `leave`, le temps d'ignorer les
//   passages d'une fenêtre à l'autre ;
// - premier plan inconnu : rien ne change, sauf si Windows a déjà rentré sa barre.
class NativeReveal {
public:
    constexpr NativeReveal(std::int64_t grace, std::int64_t leave) noexcept
        : grace_(grace), leave_(leave) {}

    constexpr void Start(std::int64_t now) noexcept {
        active_ = true;
        tookFocus_ = false;
        startedAt_ = now;
        outsideSince_.reset();
    }
    constexpr void Stop() noexcept { active_ = false; }
    constexpr bool active() const noexcept { return active_; }
    // La barre vient d'être appelée : elle monte sans doute encore.
    constexpr bool Starting(std::int64_t now) const noexcept {
        return active_ && now - startedAt_ < grace_;
    }

    // `retracted` : Windows a rentré sa barre. Renvoie true s'il faut la remasquer.
    constexpr bool Observe(RevealFocus focus, bool retracted, std::int64_t now) noexcept {
        if (!active_) {
            return false;
        }
        if (focus == RevealFocus::Native) {
            tookFocus_ = true;
            outsideSince_.reset();
            return false;
        }
        if (!tookFocus_) {
            return now - startedAt_ >= grace_;
        }
        if (focus == RevealFocus::Unknown && !retracted) {
            return false;
        }
        if (!outsideSince_) {
            outsideSince_ = now;
        }
        return now - *outsideSince_ >= leave_;
    }

private:
    std::int64_t grace_;
    std::int64_t leave_;
    std::int64_t startedAt_ = 0;
    std::optional<std::int64_t> outsideSince_;
    bool active_ = false;
    bool tookFocus_ = false;
};

// Windows rentre sa barre en la descendant hors de l'écran, à deux pixels près.
constexpr bool NativeRetracted(const Rect& bar, int screenBottom, int dpi) noexcept {
    return bar.top >= screenBottom - ScaleDip(4, dpi);
}

inline constexpr int kHideButtonWidthDip = 98;
inline constexpr int kHideButtonHeightDip = 30;
inline constexpr int kHideTabHeightDip = 24;
inline constexpr int kHideButtonGapDip = 10;
// Place laissée à la zone de droite de Windows quand sa position est inconnue.
inline constexpr int kNativeTrayFallbackDip = 420;

// Bouton « Masquer », juste à gauche de la zone de notification de Windows, dont
// `trayLeft` est le bord gauche. Coordonnées d'écran. Deux places :
// - dans la barre de Windows, d'habitude (`menu` nul) ;
// - en languette sur son bord, à gauche du menu ouvert `menu` : Windows met alors sa
//   barre devant toutes les fenêtres ordinaires, le bouton serait caché dessous.
constexpr Rect PlaceHideButton(const Rect& bar, int trayLeft, const Rect* menu,
                               int dpi) noexcept {
    const int width = ScaleDip(kHideButtonWidthDip, dpi);
    const int gap = ScaleDip(kHideButtonGapDip, dpi);
    if (trayLeft - gap - width < bar.left || trayLeft >= bar.right) {
        trayLeft = bar.right - ScaleDip(kNativeTrayFallbackDip, dpi);
    }
    int right = trayLeft - gap;
    if (menu) {
        // Un menu ouvert tout à gauche ne laisse pas de place avant lui.
        if (menu->left < menu->right && menu->left - gap - width >= bar.left) {
            right = std::min(right, menu->left - gap);
        }
        return {right - width, bar.top - ScaleDip(kHideTabHeightDip, dpi), right, bar.top};
    }
    const int height = ScaleDip(kHideButtonHeightDip, dpi);
    const int top = bar.top + (bar.bottom - bar.top - height) / 2;
    return {right - width, top, right, top + height};
}

}  // namespace seventaskbar
