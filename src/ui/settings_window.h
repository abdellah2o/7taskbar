#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>

#include "core/config.h"

namespace seventaskbar {

// Fenêtre « Paramètres de 7taskbar » : modifie config.json sans éditeur de
// texte (listes déroulantes, curseurs, cases à cocher), avec OK, Annuler et
// Appliquer. Les épingles et les clés inconnues ne sont pas touchées. Une seule
// fenêtre à la fois. Réservé au fil d'interface.
class SettingsWindow {
public:
    // Enregistre et applique les réglages ; false en cas d'échec.
    using Apply = std::function<bool(const Config&)>;

    SettingsWindow() = default;
    ~SettingsWindow();
    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;

    // Ouvre la fenêtre sur `current`, ou la ramène au premier plan.
    void Show(HINSTANCE instance, const Config& current, Apply apply) noexcept;
    // Navigation au clavier (Tab, Entrée, Échap) : à appeler dans la boucle de
    // messages ; true si le message a été traité.
    static bool PreTranslate(MSG* message) noexcept;

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    void CreateControls() noexcept;
    void Load(const Config& config) noexcept;
    Config Read() const;
    void UpdateStates() noexcept;
    void UpdateValue(int id) noexcept;
    void SetDirty(bool dirty) noexcept;
    bool ApplyNow() noexcept;
    void PickColor() noexcept;
    HWND Item(int id) const noexcept { return GetDlgItem(window_, id); }

    HWND window_ = nullptr;
    HFONT font_ = nullptr;
    HBRUSH swatch_ = nullptr;
    HICON bigIcon_ = nullptr;
    HICON smallIcon_ = nullptr;
    Config base_;  // épingles et autres valeurs non éditées
    Apply apply_;
    std::uint32_t customColor_ = 0x2E6BC4u;  // 0xRRGGBB
    bool dirty_ = false;
    bool loading_ = false;
};

}  // namespace seventaskbar
