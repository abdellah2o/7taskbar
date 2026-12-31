#pragma once

#include <algorithm>
#include <cstddef>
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
