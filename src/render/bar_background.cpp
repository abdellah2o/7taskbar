#include "render/bar_background.h"

#include <wrl/client.h>

#include "core/color.h"
#include "render/gradients.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr float kTintOpacity = 0.45f;

}  // namespace

void PaintBarBackground(ID2D1DeviceContext* context, float width, float height, float line,
                        std::uint32_t colorization) noexcept {
    const D2D1_RECT_F bar = D2D1::RectF(0.0f, 0.0f, width, height);

    const Rgba tint = GlassTint(colorization, kTintOpacity);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(D2D1::ColorF(tint.r, tint.g, tint.b, tint.a),
                                              &brush))) {
        return;
    }
    context->FillRectangle(bar, brush.Get());

    // Assombrissement, plus marqué vers le bas.
    const D2D1_GRADIENT_STOP shade[] = {
        {0.0f, D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.18f)},
        {1.0f, D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.45f)},
    };
    if (const auto gradient = VerticalGradient(context, 0.0f, height, shade)) {
        context->FillRectangle(bar, gradient.Get());
    }

    // Reflet sur la moitié haute.
    const D2D1_GRADIENT_STOP sheen[] = {
        {0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.22f)},
        {1.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.06f)},
    };
    if (const auto gradient = VerticalGradient(context, 0.0f, height * 0.5f, sheen)) {
        context->FillRectangle(D2D1::RectF(0.0f, 0.0f, width, height * 0.5f),
                               gradient.Get());
    }

    // Bord haut : un filet sombre, puis le liseré clair juste en dessous.
    brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.55f));
    context->FillRectangle(D2D1::RectF(0.0f, 0.0f, width, line), brush.Get());
    brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.38f));
    context->FillRectangle(D2D1::RectF(0.0f, line, width, line * 2.0f), brush.Get());
}

}  // namespace seventaskbar
