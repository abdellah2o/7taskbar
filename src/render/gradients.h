#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstddef>

namespace seventaskbar {

// Collection d'arrêts de dégradé, réutilisée d'une image à l'autre : la créer
// alloue une texture, bien plus coûteuse que le pinceau. Pour que la réserve
// serve, une animation doit faire varier l'opacité du pinceau, pas les arrêts.
Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> CachedStops(
    ID2D1DeviceContext* context, const D2D1_GRADIENT_STOP* stops, UINT32 count) noexcept;
void ClearGradientCache() noexcept;

// Pinceau dégradé vertical entre `top` et `bottom`, ou nullptr.
template <std::size_t N>
Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> VerticalGradient(
    ID2D1DeviceContext* context, float top, float bottom,
    const D2D1_GRADIENT_STOP (&stops)[N]) noexcept {
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    if (const auto collection = CachedStops(context, stops, static_cast<UINT32>(N))) {
        context->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0.0f, top),
                                                D2D1::Point2F(0.0f, bottom)),
            collection.Get(), &brush);
    }
    return brush;
}

// Pinceau dégradé radial elliptique, ou nullptr.
template <std::size_t N>
Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> RadialGradient(
    ID2D1DeviceContext* context, D2D1_POINT_2F center, float radiusX, float radiusY,
    const D2D1_GRADIENT_STOP (&stops)[N]) noexcept {
    Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> brush;
    if (const auto collection = CachedStops(context, stops, static_cast<UINT32>(N))) {
        context->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(center, D2D1::Point2F(), radiusX, radiusY),
            collection.Get(), &brush);
    }
    return brush;
}

}  // namespace seventaskbar
