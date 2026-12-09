#include "render/bar_background.h"

#include <wrl/client.h>

#include "core/color.h"
#include "render/gradients.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr float kTintOpacity = 0.45f;
// Assombrissement uniforme de la barre : la moyenne de l'ancien dégradé
// (0,18 en haut, 0,45 en bas).
constexpr float kBarShade = 0.31f;
// Part des liserés conservée quand le reste du verre est invisible.
constexpr float kMinimumEdge = 0.4f;
// Verre façon menu d'Open-Shell : assombrissement en haut, au milieu, en bas.
// Calé sur le menu (0,50 / 0,36 / 0,42), puis éclairci d'un cinquième à la
// demande de l'utilisateur.
constexpr float kMenuTop = 0.60f;
constexpr float kMenuMiddle = 0.43f;
constexpr float kMenuBottom = 0.50f;

}  // namespace

void PaintMenuGlass(ID2D1DeviceContext* context, float width, float height,
                    std::uint32_t color) noexcept {
    const auto shade = [color](float factor) {
        const std::uint32_t c = ScaleColor(color, factor);
        return D2D1::ColorF(static_cast<float>((c >> 16) & 0xFFu) / 255.0f,
                            static_cast<float>((c >> 8) & 0xFFu) / 255.0f,
                            static_cast<float>(c & 0xFFu) / 255.0f, 1.0f);
    };
    const D2D1_RECT_F bar = D2D1::RectF(0.0f, 0.0f, width, height);
    const D2D1_GRADIENT_STOP body[] = {
        {0.0f, shade(kMenuTop)},
        {0.5f, shade(kMenuMiddle)},
        {1.0f, shade(kMenuBottom)},
    };
    if (const auto gradient = VerticalGradient(context, 0.0f, height, body)) {
        context->FillRectangle(bar, gradient.Get());
    }
    const D2D1_GRADIENT_STOP sheen[] = {
        {0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.10f)},
        {1.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.02f)},
    };
    if (const auto gradient = VerticalGradient(context, 0.0f, height * 0.5f, sheen)) {
        context->FillRectangle(D2D1::RectF(0.0f, 0.0f, width, height * 0.5f), gradient.Get());
    }
}

void PaintGlassLayers(ID2D1DeviceContext* context, const D2D1_RECT_F& area,
                      std::uint32_t colorization, float strength) noexcept {
    if (strength <= 0.0f) {
        return;
    }
    const float height = area.bottom - area.top;
    const Rgba tint = GlassTint(colorization, kTintOpacity * strength);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(context->CreateSolidColorBrush(D2D1::ColorF(tint.r, tint.g, tint.b, tint.a),
                                                 &brush))) {
        context->FillRectangle(area, brush.Get());
    }

    // Assombrissement, plus marqué vers le bas.
    const D2D1_GRADIENT_STOP shade[] = {
        {0.0f, D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.18f)},
        {1.0f, D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.45f)},
    };
    if (const auto gradient = VerticalGradient(context, area.top, area.bottom, shade)) {
        gradient->SetOpacity(strength);
        context->FillRectangle(area, gradient.Get());
    }

    // Reflet sur la moitié haute.
    const D2D1_GRADIENT_STOP sheen[] = {
        {0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.22f)},
        {1.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.06f)},
    };
    const float middle = area.top + height * 0.5f;
    if (const auto gradient = VerticalGradient(context, area.top, middle, sheen)) {
        gradient->SetOpacity(strength);
        context->FillRectangle(D2D1::RectF(area.left, area.top, area.right, middle),
                               gradient.Get());
    }
}

void PaintBarBackground(ID2D1DeviceContext* context, float width, float height, float line,
                        std::uint32_t colorization, float strength) noexcept {
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f), &brush))) {
        return;
    }
    // Sous Windows 7, le corps de la barre est uniforme de haut en bas (mesuré
    // sur un fond uni : même couleur de la troisième ligne à la dernière) : la
    // teinte, puis un assombrissement constant, sans reflet coupé à mi-hauteur.
    // Les panneaux (miniatures) gardent leur verre en dégradé.
    if (strength > 0.0f) {
        const Rgba tint = GlassTint(colorization, kTintOpacity * strength);
        brush->SetColor(D2D1::ColorF(tint.r, tint.g, tint.b, tint.a));
        context->FillRectangle(D2D1::RectF(0.0f, 0.0f, width, height), brush.Get());
        brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, kBarShade * strength));
        context->FillRectangle(D2D1::RectF(0.0f, 0.0f, width, height), brush.Get());
    }

    // Bord haut : un filet sombre, puis le liseré clair juste en dessous.
    const float edge = kMinimumEdge + (1.0f - kMinimumEdge) * strength;
    brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.55f * edge));
    context->FillRectangle(D2D1::RectF(0.0f, 0.0f, width, line), brush.Get());
    brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.38f * edge));
    context->FillRectangle(D2D1::RectF(0.0f, line, width, line * 2.0f), brush.Get());
}

}  // namespace seventaskbar
