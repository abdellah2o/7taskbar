#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstddef>

namespace seventaskbar {

// Pinceau dégradé vertical entre `top` et `bottom`, ou nullptr.
template <std::size_t N>
Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> VerticalGradient(
    ID2D1DeviceContext* context, float top, float bottom,
    const D2D1_GRADIENT_STOP (&stops)[N]) noexcept {
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    if (SUCCEEDED(context->CreateGradientStopCollection(stops, static_cast<UINT32>(N),
                                                        &collection))) {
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
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
    Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> brush;
    if (SUCCEEDED(context->CreateGradientStopCollection(stops, static_cast<UINT32>(N),
                                                        &collection))) {
        context->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(center, D2D1::Point2F(), radiusX, radiusY),
            collection.Get(), &brush);
    }
    return brush;
}

}  // namespace seventaskbar
