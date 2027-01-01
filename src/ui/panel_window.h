#pragma once

#include <windows.h>

#include <commctrl.h>

#include <cstdint>
#include <memory>
#include <string>

#include "core/geometry.h"
#include "core/panel_layout.h"
#include "render/aero_panel.h"
#include "render/backdrop.h"
#include "render/panel_text.h"
#include "render/surface.h"
#include "shell/wallpaper.h"
#include "ui/layer_window.h"

namespace seventaskbar {

// Fenêtre façon Windows 7 ouverte depuis la zone de notification : cadre de verre,
// ombre, place au-dessus de la barre, fermeture. Le volume et le calendrier en dérivent.
//
// Elle prend le clavier tant qu'elle est ouverte. Elle se ferme avec Échap, quand une
// autre fenêtre passe au premier plan, ou par un clic ailleurs (y compris sur la barre,
// qui ne prend jamais le premier plan).
class PanelWindow {
public:
    PanelWindow() = default;
    virtual ~PanelWindow();
    PanelWindow(const PanelWindow&) = delete;
    PanelWindow& operator=(const PanelWindow&) = delete;

    bool Create(HINSTANCE instance) noexcept;
    // `anchor` : l'élément cliqué, à l'écran ; `barTop` : le haut de la barre.
    // Renvoie false si elle ne peut pas s'ouvrir.
    bool Toggle(const Rect& anchor, int barTop, std::uint32_t colorization) noexcept;
    void Hide() noexcept;
    bool visible() const noexcept { return visible_; }
    HWND window() const noexcept { return window_; }

protected:
    virtual const wchar_t* ClassName() const noexcept = 0;
    virtual Size DipSize() const noexcept = 0;
    // Appelé avant l'ouverture. Renvoie false pour y renoncer.
    virtual bool OnOpen() noexcept = 0;
    virtual void OnClose() noexcept {}
    virtual void Paint(ID2D1DeviceContext* context, const AeroPanelStyle& style,
                       PanelText& text) = 0;
    // Souris en unités depuis le coin du cadre ; `message` : WM_MOUSEMOVE, WM_LBUTTONDOWN...
    virtual void OnMouse(UINT message, double x, double y) noexcept = 0;
    virtual void OnMouseLeave() noexcept = 0;
    virtual void OnKey(WPARAM key) noexcept = 0;
    virtual void OnKeyUp(WPARAM) noexcept {}
    virtual void OnCharacter(wchar_t) noexcept {}
    // `modified` : Maj ou Ctrl enfoncée.
    virtual void OnWheel(int delta, bool modified) noexcept = 0;
    virtual void OnTimer(UINT_PTR id) noexcept = 0;
    // Curseur en forme de main au-dessus d'un lien.
    virtual bool OverLink() const noexcept = 0;

    void Redraw() noexcept;
    int dpi() const noexcept { return dpi_; }
    const Rect& frame() const noexcept { return frame_; }
    HINSTANCE instance() const noexcept { return instance_; }
    // Infobulle de Windows sur une zone de la fenêtre (unités).
    void SetTip(UINT id, const Rect& dip, const std::wstring& text) noexcept;

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    bool Show(const Rect& anchor, int barTop, std::uint32_t colorization) noexcept;
    void CaptureBehind(const Rect& screen) noexcept;
    // Un clic ailleurs, relevé régulièrement : pas de crochet global.
    void WatchClicks() noexcept;

    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    HWND tooltip_ = nullptr;
    HWND previous_ = nullptr;  // fenêtre au premier plan avant l'ouverture
    LayerWindow shadow_;
    CompositionSurface surface_;
    BackdropCache backdrop_;
    std::shared_ptr<const WallpaperStrip> behind_;  // capture à l'ouverture
    PanelText text_;
    Rect frame_;   // à l'écran, en pixels
    Rect anchor_;  // un clic dessus est traité par la barre
    std::uint32_t colorization_ = 0xFF74B8FCu;
    int dpi_ = 96;
    bool visible_ = false;
    bool buttonsDown_ = false;
};

}  // namespace seventaskbar
