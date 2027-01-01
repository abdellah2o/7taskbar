#pragma once

#include <d2d1_1.h>

#include <string>

#include "core/panel_layout.h"
#include "render/aero_panel.h"
#include "render/panel_text.h"

namespace seventaskbar {

struct VolumeVisual {
    AeroPanelStyle style;
    int volume = 0;       // 0 à 100
    float peak = 0.0f;    // niveau du son, de 0 à 1, avant réglage du volume
    bool muted = false;
    bool dragging = false;
    bool onThumb = false;  // souris sur le curseur
    VolumePart hover = VolumePart::None;
    VolumePart pressed = VolumePart::None;
    std::wstring mixer;  // lien du bas
};

// Fenêtre du volume façon Windows 7, cadre compris. Tout est dessiné par code.
void PaintVolumePanel(ID2D1DeviceContext* context, const VolumeVisual& visual,
                      PanelText& text) noexcept;

// Bulle à gauche du curseur pendant un glissement : la valeur, sur fond dégradé, ombre
// comprise. `Size` en unités.
inline constexpr int kVolumeBubbleHeightDip = 20;
inline constexpr int kVolumeBubbleShadowDip = 4;
constexpr int VolumeBubbleWidthDip(int volume) noexcept {
    return volume >= 100 ? 31 : volume >= 10 ? 25 : 19;
}
void PaintVolumeBubble(ID2D1DeviceContext* context, int volume, int dpi,
                       PanelText& text) noexcept;

}  // namespace seventaskbar
