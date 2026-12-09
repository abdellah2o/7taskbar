#include "render/notification_paint.h"

#include <d2d1effects.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

#include "render/buttons.h"
#include "render/gradients.h"
#include "render/metrics.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

D2D1_COLOR_F White(float alpha) noexcept { return D2D1::ColorF(1.0f, 1.0f, 1.0f, alpha); }
D2D1_COLOR_F Black(float alpha) noexcept { return D2D1::ColorF(0.0f, 0.0f, 0.0f, alpha); }

D2D1_RECT_F ToF(const Rect& r) noexcept {
    return D2D1::RectF(static_cast<float>(r.left), static_cast<float>(r.top),
                       static_cast<float>(r.right), static_cast<float>(r.bottom));
}

// Trace les symboles en blanc ; leur ombre est ajoutée après coup (GlyphLayer).
struct Pen {
    ID2D1DeviceContext* context;
    ID2D1SolidColorBrush* brush;
    float u;  // une unité indépendante du DPI, en pixels
    float cx;
    float cy;

    D2D1_POINT_2F At(float x, float y, float shift) const noexcept {
        return D2D1::Point2F(cx + x * u + shift, cy + y * u + shift);
    }
    template <typename Draw>
    void Shadowed(const Draw& draw) const noexcept {
        brush->SetColor(White(0.95f));
        draw(0.0f);
    }
    void Fill(float left, float top, float right, float bottom) const noexcept {
        Shadowed([&](float s) {
            const D2D1_POINT_2F a = At(left, top, s);
            const D2D1_POINT_2F b = At(right, bottom, s);
            context->FillRectangle(D2D1::RectF(a.x, a.y, b.x, b.y), brush);
        });
    }
    void Line(float x1, float y1, float x2, float y2, float width) const noexcept {
        Shadowed([&](float s) {
            context->DrawLine(At(x1, y1, s), At(x2, y2, s), brush, width * u);
        });
    }
    void Polygon(const D2D1_POINT_2F* points, UINT count) const noexcept {
        ComPtr<ID2D1Factory> factory;
        context->GetFactory(&factory);
        Shadowed([&](float s) {
            ComPtr<ID2D1PathGeometry> path;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
                return;
            }
            sink->BeginFigure(At(points[0].x, points[0].y, s), D2D1_FIGURE_BEGIN_FILLED);
            for (UINT i = 1; i < count; ++i) {
                sink->AddLine(At(points[i].x, points[i].y, s));
            }
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(sink->Close())) {
                context->FillGeometry(path.Get(), brush);
            }
        });
    }
    // Arc de cercle ouvert vers la droite ou vers le haut.
    void Arc(float x, float y, float radius, float fromDegrees, float toDegrees,
             float width) const noexcept {
        constexpr int kSteps = 10;
        float previousX = 0.0f;
        float previousY = 0.0f;
        for (int i = 0; i <= kSteps; ++i) {
            const float angle = (fromDegrees + (toDegrees - fromDegrees) *
                                                   static_cast<float>(i) / kSteps) *
                                3.14159265f / 180.0f;
            const float px = x + radius * std::cos(angle);
            const float py = y + radius * std::sin(angle);
            if (i > 0) {
                Line(previousX, previousY, px, py, width);
            }
            previousX = px;
            previousY = py;
        }
    }
};

void PaintCross(const Pen& pen) noexcept {
    pen.brush->SetColor(D2D1::ColorF(0.90f, 0.20f, 0.14f));
    const auto line = [&pen](float x1, float y1, float x2, float y2) {
        pen.context->DrawLine(pen.At(x1, y1, 0.0f), pen.At(x2, y2, 0.0f), pen.brush,
                              1.6f * pen.u);
    };
    line(1.5f, 1.5f, 7.0f, 7.0f);
    line(7.0f, 1.5f, 1.5f, 7.0f);
}

void PaintVolume(const Pen& pen, const SystemStatus& status) noexcept {
    const D2D1_POINT_2F speaker[] = {{-7.0f, -2.5f}, {-4.0f, -2.5f}, {0.0f, -6.5f},
                                     {0.0f, 6.5f},   {-4.0f, 2.5f},  {-7.0f, 2.5f}};
    pen.Polygon(speaker, static_cast<UINT>(std::size(speaker)));
    if (status.muted || !status.hasAudio) {
        PaintCross(pen);
        return;
    }
    // Une à trois ondes selon le niveau.
    const int waves = status.volume == 0 ? 0 : 1 + std::min(2, status.volume * 3 / 101);
    for (int i = 0; i < waves; ++i) {
        pen.Arc(0.0f, 0.0f, 2.8f + 2.4f * static_cast<float>(i), -45.0f, 45.0f, 0.9f);
    }
}

void PaintNetwork(const Pen& pen, NetworkKind kind) noexcept {
    if (kind == NetworkKind::Wireless) {
        for (int i = 0; i < 5; ++i) {
            const float x = -7.0f + 3.0f * static_cast<float>(i);
            pen.Fill(x, 3.0f - 2.2f * static_cast<float>(i), x + 1.6f, 6.0f);
        }
        return;
    }
    // Écran sur pied, relié par un câble.
    pen.Line(-6.5f, -5.5f, 4.5f, -5.5f, 1.0f);
    pen.Line(-6.5f, 2.5f, 4.5f, 2.5f, 1.0f);
    pen.Line(-6.0f, -5.5f, -6.0f, 2.5f, 1.0f);
    pen.Line(4.0f, -5.5f, 4.0f, 2.5f, 1.0f);
    pen.Fill(-1.75f, 2.5f, -0.25f, 5.0f);
    pen.Fill(-4.5f, 5.0f, 2.5f, 6.1f);
    pen.Line(6.5f, -1.0f, 6.5f, 6.0f, 1.0f);
    pen.Fill(5.25f, -3.25f, 7.75f, -0.75f);
    if (kind == NetworkKind::None) {
        PaintCross(pen);
    }
}

void PaintBattery(const Pen& pen, const SystemStatus& status) noexcept {
    pen.Line(-4.0f, -5.0f, 4.0f, -5.0f, 0.9f);
    pen.Line(-4.0f, 7.0f, 4.0f, 7.0f, 0.9f);
    pen.Line(-3.5f, -5.0f, -3.5f, 7.0f, 0.9f);
    pen.Line(3.5f, -5.0f, 3.5f, 7.0f, 0.9f);
    pen.Fill(-1.5f, -7.0f, 1.5f, -5.0f);
    const float level = static_cast<float>(std::clamp(status.battery, 0, 100)) / 100.0f;
    pen.Fill(-2.0f, 5.8f - 9.6f * level, 2.0f, 5.8f);
    if (status.charging) {
        const D2D1_POINT_2F bolt[] = {{5.5f, -6.0f}, {2.0f, 1.0f},  {4.5f, 1.0f},
                                      {3.0f, 7.0f},  {8.0f, -1.0f}, {5.5f, -1.0f},
                                      {8.0f, -6.0f}};
        pen.Polygon(bolt, static_cast<UINT>(std::size(bolt)));
    }
}

// Halo sombre et diffus autour des symboles blancs, comme sur la barre de
// Windows 7 : les symboles sont tracés dans une liste de commandes, leur
// silhouette est largement floutée et peinte en dessous, assez légère pour ne
// pas ressortir de la barre.
constexpr float kGlyphShadowSigma = 1.6f;  // unités
constexpr float kGlyphShadowAlpha = 0.85f;

// `passes` : nombre de couches d'ombre (2 : halo renforcé, flèche enfoncée).
// `hover` : force d'un halo noir supplémentaire, très léger et diffus (survol).
template <typename Paint>
void PaintWithHalo(ID2D1DeviceContext* context, float u, const Paint& paint,
                   int passes = 1, float hover = 0.0f) noexcept {
    ComPtr<ID2D1CommandList> glyphs;
    ComPtr<ID2D1Image> previous;
    ComPtr<ID2D1Effect> shadow;
    if (FAILED(context->CreateCommandList(&glyphs)) ||
        FAILED(context->CreateEffect(CLSID_D2D1Shadow, &shadow))) {
        paint();  // sans ombre plutôt que sans symbole
        return;
    }
    context->GetTarget(&previous);
    context->SetTarget(glyphs.Get());
    paint();
    context->SetTarget(previous.Get());
    if (FAILED(glyphs->Close())) {
        return;
    }
    shadow->SetInput(0, glyphs.Get());
    shadow->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, kGlyphShadowSigma * u);
    shadow->SetValue(D2D1_SHADOW_PROP_COLOR,
                     D2D1::Vector4F(0.0f, 0.0f, 0.0f, kGlyphShadowAlpha));
    ComPtr<ID2D1Effect> wide;
    if (hover > 0.0f && SUCCEEDED(context->CreateEffect(CLSID_D2D1Shadow, &wide))) {
        wide->SetInput(0, glyphs.Get());
        wide->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, 3.0f * u);
        wide->SetValue(D2D1_SHADOW_PROP_COLOR,
                       D2D1::Vector4F(0.0f, 0.0f, 0.0f, 0.32f * std::min(hover, 1.0f)));
        context->DrawImage(wide.Get());
    }
    for (int i = 0; i < passes; ++i) {
        context->DrawImage(shadow.Get());
    }
    context->DrawImage(glyphs.Get());
}

void PaintShowDesktop(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                      bool hover, bool pressed) noexcept {
    const float level = pressed ? 0.5f : hover ? 1.0f : 0.45f;
    const D2D1_GRADIENT_STOP glass[] = {
        {0.0f, White(0.34f * level)},
        {0.5f, White(0.14f * level)},
        {1.0f, White(0.24f * level)},
    };
    if (const auto brush = VerticalGradient(context, box.top, box.bottom, glass)) {
        context->FillRectangle(box, brush.Get());
    }
    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(context->CreateSolidColorBrush(Black(0.55f), &brush))) {
        context->FillRectangle(D2D1::RectF(box.left, box.top, box.left + line, box.bottom),
                               brush.Get());
        brush->SetColor(White(0.45f));
        context->FillRectangle(D2D1::RectF(box.left + line, box.top,
                                           box.left + line * 2.0f, box.bottom),
                               brush.Get());
    }
}

}  // namespace

float MeasureClock(GlowText& text, const std::wstring& time, const std::wstring& date,
                   int dpi) noexcept {
    return std::max(text.Measure(time, dpi), text.Measure(date, dpi));
}

void PaintZoneHighlight(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                        bool pressed) noexcept {
    const float level = pressed ? 0.5f : 1.0f;
    const D2D1_ROUNDED_RECT shape = D2D1::RoundedRect(
        D2D1::RectF(box.left + line * 0.5f, box.top + line * 3.0f, box.right - line * 0.5f,
                    box.bottom - line * 2.0f),
        line * 2.0f, line * 2.0f);
    const D2D1_GRADIENT_STOP fill[] = {
        {0.0f, White(0.30f * level)},
        {0.5f, White(0.10f * level)},
        {1.0f, White(0.20f * level)},
    };
    if (const auto brush = VerticalGradient(context, box.top, box.bottom, fill)) {
        context->FillRoundedRectangle(shape, brush.Get());
    }
    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(context->CreateSolidColorBrush(White(0.40f), &brush))) {
        context->DrawRoundedRectangle(shape, brush.Get(), line);
    }
}

// Icône de la zone de droite survolée (indicateurs, icônes d'applications),
// comme sous Windows 7 : pas de verre, un filet gravé fin de chaque côté
// (trait sombre puis trait clair), estompé à ses extrémités, et une petite lueur
// blanche sous l'icône. Enfoncée : la lueur est plus vive.
static void PaintIconHover(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                           float u, bool pressed) noexcept {
    const float height = box.bottom - box.top;
    const float top = std::floor(box.top + height * 0.18f);
    const float bottom = std::ceil(box.bottom - height * 0.14f);
    const D2D1_GRADIENT_STOP dark[] = {
        {0.0f, Black(0.0f)}, {0.2f, Black(0.45f)}, {0.8f, Black(0.45f)}, {1.0f, Black(0.0f)},
    };
    const D2D1_GRADIENT_STOP light[] = {
        {0.0f, White(0.0f)}, {0.2f, White(0.32f)}, {0.8f, White(0.32f)}, {1.0f, White(0.0f)},
    };
    const auto darkBrush = VerticalGradient(context, top, bottom, dark);
    const auto lightBrush = VerticalGradient(context, top, bottom, light);
    if (darkBrush && lightBrush) {
        for (const float x : {std::floor(box.left), std::floor(box.right) - 2.0f * line}) {
            context->FillRectangle(D2D1::RectF(x, top, x + line, bottom), darkBrush.Get());
            context->FillRectangle(D2D1::RectF(x + line, top, x + 2.0f * line, bottom),
                                   lightBrush.Get());
        }
    }
    // Lueur blanche en bas, sous l'icône.
    (void)pressed;
    DrawBottomGlow(context, box, u, 1.0f);
}

// Flèche survolée : petit bouton de verre carré, en relief comme sous Windows 7.
// Contour sombre, moitié haute plus claire avec une cassure nette au milieu,
// liseré clair intérieur. Enfoncé : le même verre, plus opaque, contour plus
// marqué.
static void PaintArrowButton(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                      bool pressed) noexcept {
    const float side = std::floor(std::min(box.right - box.left, box.bottom - box.top));
    const float left = std::floor((box.left + box.right - side) * 0.5f);
    const float top = std::floor((box.top + box.bottom - side) * 0.5f);
    const D2D1_RECT_F square = D2D1::RectF(left, top, left + side, top + side);
    const float radius = line * 2.0f;
    const D2D1_ROUNDED_RECT outer = D2D1::RoundedRect(
        D2D1::RectF(square.left + line * 0.5f, square.top + line * 0.5f,
                    square.right - line * 0.5f, square.bottom - line * 0.5f),
        radius, radius);
    const D2D1_GRADIENT_STOP raised[] = {
        {0.0f, White(0.55f)},  {0.48f, White(0.26f)}, {0.50f, White(0.08f)},
        {0.85f, White(0.14f)}, {1.0f, White(0.28f)},
    };
    const D2D1_GRADIENT_STOP denser[] = {
        {0.0f, White(0.78f)},  {0.48f, White(0.46f)}, {0.50f, White(0.24f)},
        {0.85f, White(0.30f)}, {1.0f, White(0.44f)},
    };
    const auto fill = pressed ? VerticalGradient(context, square.top, square.bottom, denser)
                              : VerticalGradient(context, square.top, square.bottom, raised);
    if (fill) {
        context->FillRoundedRectangle(outer, fill.Get());
    }
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(Black(pressed ? 0.80f : 0.60f), &brush))) {
        return;
    }
    context->DrawRoundedRectangle(outer, brush.Get(), line);
    brush->SetColor(White(pressed ? 0.75f : 0.60f));
    context->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(square.left + line * 1.5f, square.top + line * 1.5f,
                                      square.right - line * 1.5f, square.bottom - line * 1.5f),
                          radius - line * 0.5f, radius - line * 0.5f),
        brush.Get(), line);
}

void PaintNotificationArea(ID2D1DeviceContext* context, const NotificationVisual& visual,
                           int dpi, GlowText& text) noexcept {
    const float line = LineWidth(dpi);
    const float u = static_cast<float>(dpi) / 96.0f;
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(White(1.0f), &brush))) {
        return;
    }
    for (const ZoneItemVisual& v : visual.items) {
        const D2D1_RECT_F box = ToF(v.item.bounds);
        if (v.item.kind == ZoneKind::ShowDesktop) {
            PaintShowDesktop(context, box, line, v.hover, v.pressed);
            continue;
        }
        if (v.hover && v.item.kind == ZoneKind::Arrow) {
            PaintArrowButton(context, box, line, v.pressed);
        } else if (v.hover && (v.item.kind == ZoneKind::SystemIcon ||
                               v.item.kind == ZoneKind::TrayIcon)) {
            PaintIconHover(context, box, line, u, v.pressed);
        } else if (v.hover) {
            PaintZoneHighlight(context, box, line, v.pressed);  // horloge
        }
        const Pen pen{context, brush.Get(), u, std::floor((box.left + box.right) * 0.5f),
                      std::floor((box.top + box.bottom) * 0.5f)};
        switch (v.item.kind) {
            case ZoneKind::Arrow:
                PaintWithHalo(
                    context, u,
                    [&pen] {
                        const D2D1_POINT_2F up[] = {
                            {0.0f, -2.4f}, {3.7f, 2.0f}, {-3.7f, 2.0f}};
                        pen.Polygon(up, static_cast<UINT>(std::size(up)));
                    },
                    v.pressed ? 2 : 1);  // enfoncée : halo noir renforcé
                break;
            case ZoneKind::SystemIcon:
                PaintWithHalo(context, u, [&pen, &v, &visual] {
                    if (v.system == SystemIconKind::Volume) {
                        PaintVolume(pen, visual.status);
                    } else if (v.system == SystemIconKind::Network) {
                        PaintNetwork(pen, visual.status.network);
                    } else {
                        PaintBattery(pen, visual.status);
                    }
                }, 1, v.hover ? 1.0f : 0.0f);
                break;
            case ZoneKind::Clock: {
                const float middle = std::floor((box.top + box.bottom) * 0.5f);
                const float row = 16.0f * u;
                text.Draw(context, visual.time,
                          D2D1::RectF(box.left, middle - row, box.right, middle), dpi,
                          TextAlign::Center);
                text.Draw(context, visual.date,
                          D2D1::RectF(box.left, middle, box.right, middle + row), dpi,
                          TextAlign::Center);
                break;
            }
            default:
                break;
        }
    }
}

}  // namespace seventaskbar
