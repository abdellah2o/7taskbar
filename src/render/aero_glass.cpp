#include "render/aero_glass.h"

#include <d2d1effects.h>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {

ComPtr<ID2D1Image> AeroGlassImage(ID2D1DeviceContext* context, ComPtr<ID2D1Effect>& effect,
                                  ID2D1Bitmap* behind, std::uint32_t colorization,
                                  const AeroGlass& glass) noexcept {
    ComPtr<ID2D1Image> image;
    if (!behind || (!effect && FAILED(context->CreateEffect(CLSID_D2D1ColorMatrix, &effect)))) {
        return image;
    }
    // Chaque ligne : ce que donne un canal du fond (rouge, vert, bleu, opacité), puis la
    // part fixe.
    const Rgba c = GlassTint(colorization, 1.0f);
    const float red = glass.glow * kLumaRed;
    const float green = glass.glow * kLumaGreen;
    const float blue = glass.glow * kLumaBlue;
    const D2D1_MATRIX_5X4_F values = D2D1::Matrix5x4F(
        red * c.r + glass.behind, red * c.g, red * c.b, 0.0f,                 //
        green * c.r, green * c.g + glass.behind, green * c.b, 0.0f,           //
        blue * c.r, blue * c.g, blue * c.b + glass.behind, 0.0f,              //
        0.0f, 0.0f, 0.0f, 1.0f,                                               //
        glass.color * c.r, glass.color * c.g, glass.color * c.b, 0.0f);
    effect->SetInput(0, behind);
    if (SUCCEEDED(effect->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, values))) {
        effect->GetOutput(&image);
    }
    return image;
}

}  // namespace seventaskbar
