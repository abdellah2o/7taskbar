#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "render/gradients.h"

namespace seventaskbar {

constexpr D2D1_COLOR_F Hex(std::uint32_t rgb, float alpha = 1.0f) noexcept {
    return {static_cast<float>((rgb >> 16) & 0xFFu) / 255.0f,
            static_cast<float>((rgb >> 8) & 0xFFu) / 255.0f,
            static_cast<float>(rgb & 0xFFu) / 255.0f, alpha};
}

// Dessin des fenêtres du volume et du calendrier : positions en unités depuis le coin
// du cadre. Les bords droits (X, Y) tombent sur des pixels entiers à toutes les échelles.
struct PanelCanvas {
    ID2D1DeviceContext* context = nullptr;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    float u = 1.0f;     // une unité, en pixels
    float line = 1.0f;  // un filet : un nombre entier de pixels

    PanelCanvas(ID2D1DeviceContext* target, int dpi, float lineWidth) noexcept
        : context(target), u(static_cast<float>(dpi) / 96.0f), line(lineWidth) {
        context->GetFactory(&factory);
        context->CreateSolidColorBrush(Hex(0), &brush);
    }
    bool ready() const noexcept { return factory && brush; }

    float X(float x) const noexcept { return std::round(x * u); }
    float Y(float y) const noexcept { return std::round(y * u); }
    D2D1_POINT_2F At(float x, float y) const noexcept { return {x * u, y * u}; }
    D2D1_RECT_F R(float l, float t, float r, float b) const noexcept {
        return {X(l), Y(t), X(r), Y(b)};
    }
    void Box(float l, float t, float r, float b, const D2D1_COLOR_F& color) const noexcept {
        brush->SetColor(color);
        context->FillRectangle(R(l, t, r, b), brush.Get());
    }
    // Rectangle aux coins adoucis d'une unité, et son bord d'un filet.
    void Rounded(const D2D1_RECT_F& r, float radius, ID2D1Brush* fill) const noexcept {
        context->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), fill);
    }
    void Border(const D2D1_RECT_F& r, float radius, const D2D1_COLOR_F& color) const noexcept {
        brush->SetColor(color);
        const float half = line * 0.5f;
        context->DrawRoundedRectangle(
            D2D1::RoundedRect({r.left + half, r.top + half, r.right - half, r.bottom - half},
                              radius, radius),
            brush.Get(), line);
    }
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> Polygon(const D2D1_POINT_2F* points,
                                                      UINT32 count) const noexcept {
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> path;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
            return nullptr;
        }
        sink->BeginFigure(points[0], D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLines(points + 1, count - 1);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        return SUCCEEDED(sink->Close()) ? path : nullptr;
    }
    template <std::size_t N>
    void Fill(const D2D1_POINT_2F (&points)[N], ID2D1Brush* fill) const noexcept {
        if (const auto shape = Polygon(points, static_cast<UINT32>(N)); shape && fill) {
            context->FillGeometry(shape.Get(), fill);
        }
    }
    // Dégradé entre deux points quelconques.
    template <std::size_t N>
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> Linear(
        D2D1_POINT_2F from, D2D1_POINT_2F to,
        const D2D1_GRADIENT_STOP (&stops)[N]) const noexcept {
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> result;
        if (const auto collection = CachedStops(context, stops, static_cast<UINT32>(N))) {
            context->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(from, to),
                                               collection.Get(), &result);
        }
        return result;
    }
};

}  // namespace seventaskbar
