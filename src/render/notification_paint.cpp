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
    // La liste a enregistré les tracés avec la transformation courante : on ne
    // l'applique pas une seconde fois en la dessinant.
    D2D1_MATRIX_3X2_F transform{};
    context->GetTransform(&transform);
    context->SetTransform(D2D1::IdentityMatrix());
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
    context->SetTransform(transform);
}

// Bouton « Afficher le bureau », mesuré sous Windows 7 (opacités ajoutées à la
// barre) : un trait sombre à gauche et à droite (0,28), un liseré clair d'un
// filet tout autour (0,6 en haut, 0,12 au milieu, 0,38 en bas), un reflet sur
// le cinquième haut (0,36 vers 0,08) et un léger éclaircissement en bas.
// Survolé : de +0,40 de blanc en haut à +0,07 en bas ; enfoncé : de +0,74 à +0,50.
void PaintShowDesktop(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                      bool hover, bool pressed) noexcept {
    const D2D1_RECT_F inner =
        D2D1::RectF(box.left + line, box.top, box.right - line, box.bottom);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(Black(0.0f), &brush))) {
        return;
    }
    const D2D1_GRADIENT_STOP sheen[] = {
        {0.0f, White(0.36f)},
        {0.20f, White(0.08f)},
        {0.27f, White(0.0f)},
        {0.75f, White(0.0f)},
        {0.97f, White(0.10f)},
    };
    if (const auto gradient = VerticalGradient(context, box.top + 2.0f * line, box.bottom, sheen)) {
        context->FillRectangle(D2D1::RectF(inner.left + line, box.top + 2.0f * line,
                                           inner.right - line, box.bottom - line),
                               gradient.Get());
    }
    const D2D1_GRADIENT_STOP rim[] = {
        {0.0f, White(0.60f)},
        {0.5f, White(0.12f)},
        {1.0f, White(0.38f)},
    };
    if (const auto gradient = VerticalGradient(context, box.top, box.bottom, rim)) {
        const float top = box.top + line;
        context->FillRectangle(D2D1::RectF(inner.left, top, inner.left + line, box.bottom),
                               gradient.Get());
        context->FillRectangle(D2D1::RectF(inner.right - line, top, inner.right, box.bottom),
                               gradient.Get());
        brush->SetColor(White(0.60f));
        context->FillRectangle(D2D1::RectF(inner.left + line, top, inner.right - line, top + line),
                               brush.Get());
        brush->SetColor(White(0.38f));
        context->FillRectangle(D2D1::RectF(inner.left + line, box.bottom - 2.0f * line,
                                           inner.right - line, box.bottom - line),
                               brush.Get());
    }
    brush->SetColor(Black(0.28f));
    context->FillRectangle(D2D1::RectF(box.left, box.top + line, box.left + line, box.bottom),
                           brush.Get());
    context->FillRectangle(D2D1::RectF(box.right - line, box.top + line, box.right, box.bottom),
                           brush.Get());
    if (hover || pressed) {
        const D2D1_GRADIENT_STOP light[] = {
            {0.0f, White(pressed ? 0.74f : 0.40f)},
            {1.0f, White(pressed ? 0.50f : 0.07f)},
        };
        if (const auto gradient = VerticalGradient(context, box.top, box.bottom, light)) {
            context->FillRectangle(D2D1::RectF(inner.left, box.top + line, inner.right,
                                               box.bottom - line),
                                   gradient.Get());
        }
    }
}

}  // namespace

float MeasureClock(GlowText& text, const std::wstring& time, const std::wstring& date,
                   int dpi) noexcept {
    return std::max(text.Measure(time, dpi), text.Measure(date, dpi));
}

int LanguageButtonWidth(GlowText& text, const std::wstring& language, int dpi) noexcept {
    if (language.empty()) {
        return 0;
    }
    return static_cast<int>(std::ceil(text.Measure(language, dpi))) +
           ScaleDip(kLanguagePaddingDip, dpi);
}

D2D1_COLOR_F Rgb(int r, int g, int b) noexcept {
    return D2D1::ColorF(static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
                        static_cast<float>(b) / 255.0f, 1.0f);
}

// Rectangle du bouton de langue : la partie gauche de son élément (le reste est
// l'écart avant la flèche), 24 unités de haut à 6 du haut de la barre.
D2D1_RECT_F LanguageButtonRect(const D2D1_RECT_F& box, float u) noexcept {
    const float gap = std::round(static_cast<float>(RightZoneMetrics{}.languageGap) * u);
    const float top = box.top + std::round(static_cast<float>(kLanguageTopDip) * u);
    return D2D1::RectF(box.left, top, box.right - gap,
                       top + std::round(static_cast<float>(kLanguageHeightDip) * u));
}

// Bouton de langue survolé (ou menu ouvert) et enfoncé, mesuré sous Windows 7 :
// un anneau clair d'un filet en haut et en bas, un contour sombre, puis un verre
// opaque coupé net au milieu, bleu acier en haut et cyan en bas ; enfoncé, le
// même dessin presque noir.
void PaintLanguageButton(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                         float u, bool pressed) noexcept {
    const D2D1_RECT_F button = LanguageButtonRect(box, u);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(White(0.20f), &brush))) {
        return;
    }
    context->FillRoundedRectangle(D2D1::RoundedRect(button, 2.0f * line, 2.0f * line),
                                  brush.Get());
    brush->SetColor(Rgb(14, 46, 80));
    const D2D1_RECT_F border =
        D2D1::RectF(button.left, button.top + line, button.right, button.bottom - line);
    context->FillRoundedRectangle(D2D1::RoundedRect(border, line, line), brush.Get());
    const D2D1_RECT_F inside = D2D1::RectF(border.left + line, border.top + line,
                                           border.right - line, border.bottom - line);
    const float middle = std::round((inside.top + inside.bottom) * 0.5f);
    const D2D1_GRADIENT_STOP upperHover[] = {{0.0f, Rgb(82, 130, 164)}, {1.0f, Rgb(62, 112, 142)}};
    const D2D1_GRADIENT_STOP lowerHover[] = {{0.0f, Rgb(5, 86, 120)}, {1.0f, Rgb(20, 150, 180)}};
    const D2D1_GRADIENT_STOP upperPressed[] = {{0.0f, Rgb(22, 31, 41)}, {1.0f, Rgb(23, 33, 44)}};
    const D2D1_GRADIENT_STOP lowerPressed[] = {{0.0f, Rgb(5, 17, 29)}, {1.0f, Rgb(5, 17, 29)}};
    if (const auto upper = pressed ? VerticalGradient(context, inside.top, middle, upperPressed)
                                   : VerticalGradient(context, inside.top, middle, upperHover)) {
        context->FillRectangle(D2D1::RectF(inside.left, inside.top, inside.right, middle),
                               upper.Get());
    }
    if (const auto lower = pressed
                               ? VerticalGradient(context, middle, inside.bottom, lowerPressed)
                               : VerticalGradient(context, middle, inside.bottom, lowerHover)) {
        context->FillRectangle(D2D1::RectF(inside.left, middle, inside.right, inside.bottom),
                               lower.Get());
    }
    // Liseré intérieur : plus clair que le verre survolé, plus sombre enfoncé.
    const D2D1_GRADIENT_STOP rimHover[] = {{0.0f, Rgb(110, 148, 174)}, {1.0f, Rgb(99, 191, 209)}};
    const D2D1_GRADIENT_STOP rimPressed[] = {{0.0f, Rgb(16, 20, 25)}, {1.0f, Rgb(1, 5, 9)}};
    if (const auto rim = pressed ? VerticalGradient(context, inside.top, inside.bottom, rimPressed)
                                 : VerticalGradient(context, inside.top, inside.bottom, rimHover)) {
        context->FillRectangle(D2D1::RectF(inside.left, inside.top, inside.left + line,
                                           inside.bottom),
                               rim.Get());
        context->FillRectangle(D2D1::RectF(inside.right - line, inside.top, inside.right,
                                           inside.bottom),
                               rim.Get());
        context->FillRectangle(D2D1::RectF(inside.left, inside.bottom - line, inside.right,
                                           inside.bottom),
                               rim.Get());
    }
}

// Rectangle du bouton de la flèche dans sa case : 21 sur 20 unités, centré en
// largeur, un pixel sous le milieu (Windows 7).
D2D1_RECT_F ArrowButtonRect(const D2D1_RECT_F& box, float u) noexcept {
    const float width = std::round(21.0f * u);
    const float height = std::round(20.0f * u);
    const float left = std::floor((box.left + box.right - width) * 0.5f);
    const float top = std::floor((box.top + box.bottom - height) * 0.5f) + std::round(u);
    return D2D1::RectF(left, top, left + width, top + height);
}

// Flèche survolée : petit bouton de verre en relief, mesuré sous Windows 7
// (opacités ajoutées à la barre). Contour sombre de 0,30, renforcé sur les
// côtés vers le milieu (0,65) ; liseré clair intérieur ; moitié haute brillante
// (0,66 vers 0,21), cassure nette au milieu, moitié basse presque transparente.
// Enfoncé : le même verre, plus lumineux.
static void PaintArrowButton(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                             float u, bool pressed) noexcept {
    const D2D1_RECT_F square = ArrowButtonRect(box, u);
    const float radius = line * 2.0f;
    const D2D1_ROUNDED_RECT inside = D2D1::RoundedRect(
        D2D1::RectF(square.left + line, square.top + line, square.right - line,
                    square.bottom - line),
        radius - line, radius - line);
    const D2D1_GRADIENT_STOP raised[] = {
        {0.10f, White(0.66f)}, {0.45f, White(0.21f)}, {0.50f, White(0.03f)},
        {0.85f, White(0.06f)}, {0.92f, White(0.11f)},
    };
    const D2D1_GRADIENT_STOP brighter[] = {
        {0.10f, White(0.74f)}, {0.45f, White(0.39f)}, {0.50f, White(0.24f)},
        {0.85f, White(0.28f)}, {0.92f, White(0.32f)},
    };
    const auto fill = pressed ? VerticalGradient(context, square.top, square.bottom, brighter)
                              : VerticalGradient(context, square.top, square.bottom, raised);
    if (fill) {
        context->FillRoundedRectangle(inside, fill.Get());
    }
    // Liseré : une ligne claire en haut et en bas ; sur les côtés, environ 0,25
    // par-dessus le verre, sauf juste sous la ligne du haut.
    const D2D1_GRADIENT_STOP sideRaised[] = {
        {0.0f, White(0.0f)}, {0.12f, White(0.25f)}, {1.0f, White(0.28f)},
    };
    const D2D1_GRADIENT_STOP sidePressed[] = {
        {0.0f, White(0.0f)}, {0.12f, White(0.25f)}, {1.0f, White(0.26f)},
    };
    const auto side = pressed ? VerticalGradient(context, square.top, square.bottom, sidePressed)
                              : VerticalGradient(context, square.top, square.bottom, sideRaised);
    const float top = square.top + line;
    const float bottom = square.bottom - line;
    if (side) {
        context->FillRectangle(D2D1::RectF(square.left + line, top + line,
                                           square.left + 2.0f * line, bottom - line),
                               side.Get());
        context->FillRectangle(D2D1::RectF(square.right - 2.0f * line, top + line,
                                           square.right - line, bottom - line),
                               side.Get());
    }
    ComPtr<ID2D1SolidColorBrush> rim;
    if (SUCCEEDED(context->CreateSolidColorBrush(White(pressed ? 0.90f : 0.87f), &rim))) {
        context->FillRectangle(D2D1::RectF(square.left + 2.0f * line, top,
                                           square.right - 2.0f * line, top + line),
                               rim.Get());
        rim->SetColor(White(pressed ? 0.50f : 0.40f));
        context->FillRectangle(D2D1::RectF(square.left + 2.0f * line, bottom - line,
                                           square.right - 2.0f * line, bottom),
                               rim.Get());
    }
    const D2D1_GRADIENT_STOP outline[] = {
        {0.0f, Black(0.30f)}, {0.40f, Black(0.45f)}, {0.50f, Black(0.65f)},
        {0.60f, Black(0.45f)}, {1.0f, Black(0.30f)},
    };
    if (const auto brush = VerticalGradient(context, square.top, square.bottom, outline)) {
        context->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(square.left + line * 0.5f, square.top + line * 0.5f,
                                          square.right - line * 0.5f,
                                          square.bottom - line * 0.5f),
                              radius, radius),
            brush.Get(), line);
    }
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
        if (v.item.kind == ZoneKind::Language) {
            // Au repos, le texte seul ; survolé ou menu ouvert, un bouton.
            const D2D1_RECT_F button = LanguageButtonRect(box, u);
            if (v.hover) {
                PaintLanguageButton(context, box, line, u, v.pressed);
            }
            // Comme l'heure : le haut des capitales à 7 unités du haut du bouton.
            const float row = 16.0f * u;
            const float top = button.top + std::round(3.0f * u);
            text.Draw(context, visual.language,
                      D2D1::RectF(button.left, top, button.right, top + row), dpi,
                      TextAlign::Center, false);
            continue;
        }
        if (v.hover && v.item.kind == ZoneKind::Arrow) {
            PaintArrowButton(context, box, line, u, v.pressed);
        } else if (v.hover) {
            // Icônes et horloge : case gravée, comme sous Windows 7.
            DrawEngravedHover(context, box, line, u, EngravedShape::Slot, 1.0f, v.pressed);
        }
        // La flèche est centrée sur son bouton, un pixel sous le milieu.
        const float arrowShift = v.item.kind == ZoneKind::Arrow ? std::round(u) : 0.0f;
        const Pen pen{context, brush.Get(), u, std::floor((box.left + box.right) * 0.5f),
                      std::floor((box.top + box.bottom) * 0.5f) + arrowShift};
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
                // La date un pixel plus bas que la moitié (Windows 7 : haut des
                // chiffres à 8 et à 25 sur 40).
                const float low = middle + std::round(u);
                text.Draw(context, visual.date,
                          D2D1::RectF(box.left, low, box.right, low + row), dpi,
                          TextAlign::Center);
                break;
            }
            default:
                break;
        }
    }
}

}  // namespace seventaskbar
