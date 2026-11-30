#include "render/orb.h"

#include <wrl/client.h>

#include <iterator>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

// Ellipse remplie d'un dégradé radial ; `origin` est le foyer lumineux.
void FillRadial(ID2D1DeviceContext* context, const D2D1_ELLIPSE& ellipse,
                D2D1_POINT_2F origin, const D2D1_GRADIENT_STOP* stops, UINT count) noexcept {
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1RadialGradientBrush> brush;
    if (SUCCEEDED(context->CreateGradientStopCollection(stops, count, &collection)) &&
        SUCCEEDED(context->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(
                ellipse.point,
                D2D1::Point2F(origin.x - ellipse.point.x, origin.y - ellipse.point.y),
                ellipse.radiusX, ellipse.radiusY),
            collection.Get(), &brush))) {
        context->FillEllipse(ellipse, brush.Get());
    }
}

// Le « 7 » : barre supérieure et jambage oblique, aux extrémités arrondies.
void DrawEmblem(ID2D1DeviceContext* context, D2D1_POINT_2F c, float r) noexcept {
    ComPtr<ID2D1Factory> factory;
    context->GetFactory(&factory);

    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    ComPtr<ID2D1StrokeStyle> round;
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
        return;
    }
    sink->BeginFigure(D2D1::Point2F(c.x - r * 0.32f, c.y - r * 0.36f),
                      D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLine(D2D1::Point2F(c.x + r * 0.34f, c.y - r * 0.36f));
    sink->AddLine(D2D1::Point2F(c.x - r * 0.08f, c.y + r * 0.46f));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close()) ||
        FAILED(factory->CreateStrokeStyle(
            D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                        D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
            nullptr, 0, &round)) ||
        FAILED(context->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.05f, 0.15f, 0.55f),
                                              &brush))) {
        return;
    }
    context->DrawGeometry(path.Get(), brush.Get(), r * 0.30f, round.Get());
    brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.95f));
    context->DrawGeometry(path.Get(), brush.Get(), r * 0.17f, round.Get());
}

}  // namespace

void DrawOrb(ID2D1DeviceContext* context, D2D1_POINT_2F center, float radius,
             OrbState state) noexcept {
    if (state != OrbState::Normal) {
        const float halo = state == OrbState::Hover ? 0.75f : 0.45f;
        const D2D1_GRADIENT_STOP glow[] = {
            {0.65f, D2D1::ColorF(0.55f, 0.85f, 1.0f, halo)},
            {1.0f, D2D1::ColorF(0.55f, 0.85f, 1.0f, 0.0f)},
        };
        FillRadial(context, D2D1::Ellipse(center, radius * 1.3f, radius * 1.3f), center,
                   glow, static_cast<UINT>(std::size(glow)));
    }

    const float light = state == OrbState::Hover ? 0.12f
                        : state == OrbState::Pressed ? -0.12f
                                                     : 0.0f;
    const D2D1_GRADIENT_STOP body[] = {
        {0.0f, D2D1::ColorF(0.40f + light, 0.82f + light, 0.98f + light)},
        {0.5f, D2D1::ColorF(0.10f + light, 0.42f + light, 0.72f + light)},
        {1.0f, D2D1::ColorF(0.03f, 0.12f, 0.30f)},
    };
    const D2D1_ELLIPSE disc = D2D1::Ellipse(center, radius, radius);
    FillRadial(context, disc, D2D1::Point2F(center.x, center.y + radius * 0.75f), body,
               static_cast<UINT>(std::size(body)));

    DrawEmblem(context, center, radius);

    // Reflet de verre sur la partie haute.
    const D2D1_POINT_2F glossCenter = D2D1::Point2F(center.x, center.y - radius * 0.45f);
    const D2D1_GRADIENT_STOP gloss[] = {
        {0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.55f)},
        {1.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.08f)},
    };
    FillRadial(context, D2D1::Ellipse(glossCenter, radius * 0.74f, radius * 0.46f),
               D2D1::Point2F(glossCenter.x, glossCenter.y - radius * 0.3f), gloss,
               static_cast<UINT>(std::size(gloss)));

    ComPtr<ID2D1SolidColorBrush> rim;
    if (SUCCEEDED(context->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.04f, 0.12f, 0.75f),
                                                 &rim))) {
        context->DrawEllipse(disc, rim.Get(), radius * 0.09f);
        rim->SetColor(D2D1::ColorF(0.75f, 0.90f, 1.0f, 0.45f));
        context->DrawEllipse(D2D1::Ellipse(center, radius * 0.91f, radius * 0.91f),
                             rim.Get(), radius * 0.05f);
    }
}

}  // namespace seventaskbar
