#pragma once

#include <windows.h>

#include <functional>

namespace seventaskbar {

// Garde la barre de Windows affichée pendant qu'un de ses menus est ouvert. En masquage
// automatique, elle se rentrerait dès que la souris la quitte pour ce menu ; mais
// Windows ne la rentre pas tant qu'une application demande l'attention. Une fenêtre
// invisible à nous le fait, par FlashWindowEx. Elle a donc un bouton dans la barre de
// Windows, teinté en rouge par elle ; un clic dessus vaut le bouton « Masquer ».
class NativeKeeper {
public:
    NativeKeeper() = default;
    ~NativeKeeper();
    NativeKeeper(const NativeKeeper&) = delete;
    NativeKeeper& operator=(const NativeKeeper&) = delete;

    bool Create(HINSTANCE instance, std::function<void()> clicked) noexcept;
    // À appeler autant qu'on veut : ne fait rien si l'état ne change pas. Le bouton est
    // retiré un peu plus tard : appuyer dessus ferme déjà le menu qui le justifiait.
    void Hold(bool hold) noexcept;
    // Retire le bouton tout de suite.
    void Drop() noexcept;

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    void Flash(DWORD flags) noexcept;

    HWND window_ = nullptr;
    HICON bigIcon_ = nullptr;
    HICON smallIcon_ = nullptr;
    std::function<void()> clicked_;
    bool holding_ = false;    // le bouton est là
    bool releasing_ = false;  // et va être retiré
};

}  // namespace seventaskbar
