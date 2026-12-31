#include "render/hide_button_paint.h"

#include <wrl/client.h>

#include <cmath>
#include <string>

#include "render/gradients.h"
#include "render/metrics.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr float kRadiusDip = 4.0f;
constexpr float kArrowWidthDip = 9.0f;
constexpr float kArrowHeightDip = 5.0f;
constexpr float kArrowGapDip = 6.0f;

D2D1_COLOR_F Glass(int r, int g, int b) noexcept {
    return D2D1::ColorF(static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
                        static_cast<float>(b) / 255.0f, 0.94f);
}

// Filet d'épaisseur `line`, posé à l'intérieur de `box`.
void Frame(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float radius, float line,
           ID2D1Brush* brush) noexcept {
    const float half = line * 0.5f;
    context->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(box.left + half, box.top + half, box.right - half,
                                      box.bottom - half),
                          radius, radius),
        brush, line);
}

void Arrow(ID2D1DeviceContext* context, const D2D1_RECT_F& box, ID2D1Brush* brush) noexcept {
    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    context->GetFactory(&factory);
    if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
        return;
    }
    sink->BeginFigure(D2D1::Point2F(box.left, box.top), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(D2D1::Point2F(box.right, box.top));
    sink->AddLine(D2D1::Point2F((box.left + box.right) * 0.5f, box.bottom));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (SUCCEEDED(sink->Close())) {
        context->FillGeometry(path.Get(), brush);
    }
}

}  // namespace

void PaintHideButton(ID2D1DeviceContext* context, float width, float height, int dpi,
                     bool tab, bool hover, bool pressed, GlowText& text) noexcept {
    const float u = static_cast<float>(dpi) / 96.0f;
    const float line = LineWidth(dpi);
    const float radius = kRadiusDip * u;
    // Languette : le bas arrondi et ses filets sortent du cadre, donc du dessin.
    const D2D1_RECT_F box = D2D1::RectF(0.0f, 0.0f, width, tab ? height + 2.0f * radius : height);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(D2D1::ColorF(0x081C38), &brush))) {
        return;
    }
    const D2D1_GRADIENT_STOP rest[] = {{0.0f, Glass(150, 190, 226)},
                                       {0.48f, Glass(74, 128, 184)},
                                       {0.48f, Glass(24, 84, 150)},
                                       {1.0f, Glass(64, 150, 214)}};
    const D2D1_GRADIENT_STOP lit[] = {{0.0f, Glass(190, 220, 246)},
                                      {0.48f, Glass(110, 168, 222)},
                                      {0.48f, Glass(44, 118, 194)},
                                      {1.0f, Glass(110, 200, 250)}};
    const D2D1_GRADIENT_STOP down[] = {{0.0f, Glass(62, 98, 138)},
                                       {0.48f, Glass(30, 70, 116)},
                                       {0.48f, Glass(10, 46, 90)},
                                       {1.0f, Glass(34, 100, 156)}};
    const auto glass = pressed ? VerticalGradient(context, 0.0f, height, down)
                       : hover ? VerticalGradient(context, 0.0f, height, lit)
                               : VerticalGradient(context, 0.0f, height, rest);
    context->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, width, height),
                                 D2D1_ANTIALIAS_MODE_ALIASED);
    if (glass) {
        context->FillRoundedRectangle(D2D1::RoundedRect(box, radius, radius), glass.Get());
    }
    Frame(context, box, radius, line, brush.Get());
    brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, pressed ? 0.25f : 0.6f));
    Frame(context, D2D1::RectF(line, line, width - line, box.bottom - line), radius - line, line,
          brush.Get());
    context->PopAxisAlignedClip();

    try {
        const std::wstring label = L"Masquer";
        const float labelWidth = std::ceil(text.Measure(label, dpi));
        const float arrow = std::round(kArrowWidthDip * u);
        const float gap = std::round(kArrowGapDip * u);
        const float left = std::floor((width - arrow - gap - labelWidth) * 0.5f);
        const float middle = std::round(height * 0.5f);
        const float top = middle - std::floor(kArrowHeightDip * u * 0.5f);
        const D2D1_RECT_F place =
            D2D1::RectF(left, top, left + arrow, top + std::round(kArrowHeightDip * u));
        brush->SetColor(D2D1::ColorF(0.0f, 0.08f, 0.2f, 0.55f));
        Arrow(context, D2D1::RectF(place.left, place.top + line, place.right, place.bottom + line),
              brush.Get());
        brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f));
        Arrow(context, place, brush.Get());
        const float row = std::round(16.0f * u);
        const float textTop = middle - std::round(row * 0.5f);
        text.Draw(context, label,
                  D2D1::RectF(left + arrow + gap, textTop, width - 2.0f * line, textTop + row),
                  dpi);
    } catch (...) {
    }
}

}  // namespace seventaskbar
