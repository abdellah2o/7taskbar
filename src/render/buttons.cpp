#include "render/buttons.h"

#include <wrl/client.h>

#include <algorithm>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {

void DrawTaskButton(ID2D1DeviceContext* context, const ButtonVisual& button,
                    ID2D1Bitmap1* icon, int iconSize, float line) noexcept {
    const float left = static_cast<float>(button.bounds.left);
    const float top = static_cast<float>(button.bounds.top) + line * 2.0f;
    const float right = static_cast<float>(button.bounds.right);
    const float bottom = static_cast<float>(button.bounds.bottom) - line;

    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f), &brush))) {
        return;
    }
    const float fill = button.pressed  ? 0.05f
                       : button.active ? (button.hover ? 0.40f : 0.32f)
                       : button.hover  ? 0.22f
                                       : 0.12f;
    const D2D1_ROUNDED_RECT frame = D2D1::RoundedRect(
        D2D1::RectF(left + line * 0.5f, top, right - line * 0.5f, bottom), line * 2.0f,
        line * 2.0f);
    brush->SetOpacity(fill);
    context->FillRoundedRectangle(frame, brush.Get());
    brush->SetOpacity(button.active ? 0.65f : 0.38f);
    context->DrawRoundedRectangle(frame, brush.Get(), line);

    if (!icon) {
        return;
    }
    // L'icône rétrécit avec le bouton ; enfoncée, elle descend d'un filet.
    const float size = std::min(static_cast<float>(iconSize),
                                std::max(1.0f, right - left - line * 4.0f));
    const float shift = button.pressed ? line : 0.0f;
    const float x = std::floor((left + right - size) * 0.5f) + shift;
    const float y = std::floor((static_cast<float>(button.bounds.top + button.bounds.bottom) -
                                size) *
                               0.5f) +
                    shift;
    context->DrawBitmap(icon, D2D1::RectF(x, y, x + size, y + size), 1.0f,
                        D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
}

}  // namespace seventaskbar
