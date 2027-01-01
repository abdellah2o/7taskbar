#include "render/bar_background.h"

#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstddef>

#include "core/color.h"
#include "render/aero_glass.h"
#include "render/gradients.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr float kTintOpacity = 0.45f;
// Part des liserés conservée quand le reste du verre est invisible.
constexpr float kMinimumEdge = 0.4f;

// Un bout de la barre : plein de `outer` à `inner`, puis en fondu vers le milieu.
void PaintShade(ID2D1DeviceContext* context, ID2D1SolidColorBrush* brush, float outer, float inner,
                float top, float height, float unit, float strength) noexcept {
    const float fade = kBarShadeFadeDip * unit;
    const float end = inner + (inner < outer ? -fade : fade);
    brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, kBarShadeStops.front().opacity * strength));
    context->FillRectangle(
        D2D1::RectF(std::min(outer, inner), top, std::max(outer, inner), height), brush);
    std::array<D2D1_GRADIENT_STOP, kBarShadeStops.size()> stops{};
    for (std::size_t i = 0; i < stops.size(); ++i) {
        stops[i] = {kBarShadeStops[i].distance / kBarShadeFadeDip,
                    D2D1::ColorF(0.0f, 0.0f, 0.0f, kBarShadeStops[i].opacity * strength)};
    }
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> gradient;
    if (SUCCEEDED(context->CreateGradientStopCollection(
            stops.data(), static_cast<UINT32>(stops.size()), &collection)) &&
        SUCCEEDED(context->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({inner, 0.0f}, {end, 0.0f}), collection.Get(),
            &gradient))) {
        context->FillRectangle(D2D1::RectF(std::min(inner, end), top, std::max(inner, end), height),
                               gradient.Get());
    }
}

}  // namespace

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
                        std::uint32_t colorization, float strength, ID2D1Bitmap* behind,
                        ComPtr<ID2D1Effect>& effect, const BarEnds& ends, int dpi) noexcept {
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f), &brush))) {
        return;
    }
    // Sous Windows 7, le corps de la barre est uniforme de haut en bas (mesuré sur des
    // fonds unis : même couleur de la troisième ligne à la dernière). Les miniatures
    // gardent leur verre en dégradé.
    if (const auto glass = AeroGlassImage(context, effect, behind, colorization,
                                          AeroGlassFor(strength))) {
        context->DrawImage(glass.Get(), D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    } else {
        if (behind) {
            context->DrawBitmap(behind, D2D1::RectF(0.0f, 0.0f, width, height), 1.0f,
                                D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }
        const Rgba layer = GlassWithoutBehind(colorization, strength);
        brush->SetColor(D2D1::ColorF(layer.r, layer.g, layer.b, layer.a));
        context->FillRectangle(D2D1::RectF(0.0f, 0.0f, width, height), brush.Get());
    }

    const float stop = ends.stop > 0 ? static_cast<float>(ends.stop) : width;
    if (ends.right > ends.left && strength > 0.0f) {
        const float unit = static_cast<float>(dpi) / 96.0f;
        PaintShade(context, brush.Get(), 0.0f, static_cast<float>(ends.left), 2.0f * line, height,
                   unit, strength);
        PaintShade(context, brush.Get(), stop, static_cast<float>(ends.right), 2.0f * line,
                   height, unit, strength);
    }

    // Bord haut : un filet sombre, puis le liseré clair juste en dessous.
    const float edge = kMinimumEdge + (1.0f - kMinimumEdge) * strength;
    brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.60f * edge));
    context->FillRectangle(D2D1::RectF(0.0f, 0.0f, stop, line), brush.Get());
    brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.40f * edge));
    context->FillRectangle(D2D1::RectF(0.0f, line, stop, line * 2.0f), brush.Get());
}

}  // namespace seventaskbar
