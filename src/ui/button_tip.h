#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace seventaskbar {

// Infobulle d'un bouton de la barre (nom d'une appli épinglée non lancée), comme
// sous Windows 7 : après un court survol, centrée au-dessus du bouton. Infobulle
// Windows en mode suivi : la barre décide seule quand l'afficher.
class ButtonTip {
public:
    ButtonTip() = default;
    ~ButtonTip();
    ButtonTip(const ButtonTip&) = delete;
    ButtonTip& operator=(const ButtonTip&) = delete;

    bool Create(HINSTANCE instance, HWND owner) noexcept;
    // Survol du bouton `key` (0 : aucun). `button` : le bouton à l'écran, `barTop`
    // : le haut de la barre. Le même bouton survolé de nouveau ne relance rien.
    void Point(std::uint64_t key, const std::wstring& text, const RECT& button,
               int barTop) noexcept;
    void Hide() noexcept;

private:
    static void CALLBACK OnTimer(HWND window, UINT, UINT_PTR, DWORD) noexcept;
    void Show() noexcept;

    HWND tooltip_ = nullptr;
    HWND owner_ = nullptr;
    std::uint64_t key_ = 0;
    std::wstring text_;
    RECT button_{};
    int barTop_ = 0;
    bool shown_ = false;
};

}  // namespace seventaskbar
