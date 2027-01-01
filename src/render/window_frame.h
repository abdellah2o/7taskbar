#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

namespace seventaskbar {

// Contour et ombre d'une fenêtre de Windows 7, communs aux plaques de l'aperçu et aux
// fenêtres du volume et du calendrier (mesures : docs/m5.md et docs/volets.md).
// Coins de la fenêtre : presque un pan coupé, relevé au pixel. En filets : retrait
// du bord, début de la courbe et point de contrôle, depuis le coin.
struct FrameShape {
    float inset;
    float end;
    float control;
};
inline constexpr FrameShape kOuterShape{0.0f, 5.0f, 1.2f};
inline constexpr FrameShape kInnerShape{1.0f, 6.0f, 2.2f};
inline constexpr FrameShape kBlackLine{0.5f, 5.6f, 1.7f};
inline constexpr FrameShape kWhiteLine{1.5f, 6.5f, 2.8f};

Microsoft::WRL::ComPtr<ID2D1PathGeometry> FrameGeometry(ID2D1Factory* factory,
                                                        const D2D1_RECT_F& rect,
                                                        const FrameShape& shape,
                                                        float line) noexcept;

// Ombre portée, seulement hors de la fenêtre. `active` : ombre d'une fenêtre active.
void PaintWindowShadow(ID2D1DeviceContext* context, const D2D1_RECT_F& window, bool active,
                       float line) noexcept;

}  // namespace seventaskbar
