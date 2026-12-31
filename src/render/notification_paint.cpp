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

// Symboles de la zone de notification, redessinés par code d'après ceux de Windows 7
// (mesures : docs/calibrage-win7.md) : blancs et nets, sur une grille de 16 unités,
// cernés d'un filet noir à moitié opaque. Les bords droits tombent sur des pixels
// entiers à toutes les échelles.
constexpr D2D1_COLOR_F kWhite{1.0f, 1.0f, 1.0f, 1.0f};
constexpr D2D1_COLOR_F kGray{0.5f, 0.5f, 0.5f, 1.0f};
constexpr float kRimAlpha = 0.5f;

struct Glyph {
    ID2D1DeviceContext* context;
    ID2D1Factory* factory;
    ID2D1SolidColorBrush* brush;
    float u;     // une unité, en pixels
    float line;  // épaisseur du contour : un nombre entier de pixels
    float x0;    // coin de la grille
    float y0;

    float X(float x) const noexcept { return x0 + std::round(x * u); }
    float Y(float y) const noexcept { return y0 + std::round(y * u); }
    D2D1_POINT_2F At(float x, float y) const noexcept {
        return D2D1::Point2F(x0 + x * u, y0 + y * u);
    }
    void Box(float left, float top, float right, float bottom,
             const D2D1_COLOR_F& color) const noexcept {
        brush->SetColor(color);
        context->FillRectangle(D2D1::RectF(X(left), Y(top), X(right), Y(bottom)), brush);
    }
    // Le rectangle et son contour, coins adoucis de `round` filets.
    void Rim(float left, float top, float right, float bottom, float round) const noexcept {
        const float radius = round * line;
        context->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(X(left) - line, Y(top) - line, X(right) + line,
                                          Y(bottom) + line),
                              radius, radius),
            brush);
    }
    // Contour d'un ensemble de formes : dessinées en noir plein sur un calque à
    // moitié opaque, elles ne se cumulent pas.
    template <typename Paint>
    void Outline(const Paint& paint) const noexcept {
        brush->SetColor(Black(1.0f));
        context->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr,
                                                 D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                                 D2D1::IdentityMatrix(), kRimAlpha),
                           nullptr);
        paint();
        context->PopLayer();
    }
    ComPtr<ID2D1PathGeometry> Shape(const D2D1_POINT_2F* points, UINT count) const noexcept {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
            return nullptr;
        }
        sink->BeginFigure(At(points[0].x, points[0].y), D2D1_FIGURE_BEGIN_FILLED);
        for (UINT i = 1; i < count; ++i) {
            sink->AddLine(At(points[i].x, points[i].y));
        }
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        return SUCCEEDED(sink->Close()) ? path : nullptr;
    }
    // Arc ouvert vers la gauche, d'une hauteur de deux fois `reach`.
    void Arc(float x, float y, float radius, float reach, float width,
             const D2D1_COLOR_F& color) const noexcept {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
            return;
        }
        const float dx = std::sqrt(std::max(0.0f, radius * radius - reach * reach));
        sink->BeginFigure(At(x + dx, y - reach), D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddArc(D2D1::ArcSegment(At(x + dx, y + reach),
                                      D2D1::SizeF(radius * u, radius * u), 0.0f,
                                      D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (SUCCEEDED(sink->Close())) {
            brush->SetColor(color);
            context->DrawGeometry(path.Get(), brush, width * u);
        }
    }
    void Stroke(float x1, float y1, float x2, float y2, float width,
                const D2D1_COLOR_F& color) const noexcept {
        brush->SetColor(color);
        context->DrawLine(At(x1, y1), At(x2, y2), brush, width * u);
    }
    void Disc(float x, float y, float radius, const D2D1_COLOR_F& color) const noexcept {
        brush->SetColor(color);
        context->FillEllipse(D2D1::Ellipse(At(x, y), radius * u, radius * u), brush);
    }
    // Câble qui s'efface vers le bas de la grille.
    void Cable(float left, float right, float top) const noexcept {
        Box(left, top, right, 14.0f, kWhite);
        Box(left, 14.0f, right, 15.0f, White(0.67f));
        Box(left, 15.0f, right, 16.0f, White(0.41f));
    }
};

// Pastille bleue marquée d'un « ? », en bas à droite, de la taille de celles du son.
// Demandée par l'utilisateur, dessin original.
void PaintQuestionBadge(const Glyph& g) noexcept {
    g.Disc(11.5f, 11.5f, 5.0f, D2D1::ColorF(0.0f, 0.13f, 0.36f, 0.75f));
    g.Disc(11.5f, 11.5f, 4.5f, D2D1::ColorF(0.10f, 0.45f, 0.88f));
    // Crochet : trois quarts de tour depuis la gauche, puis une courte hampe.
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(g.factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
        return;
    }
    sink->BeginFigure(g.At(9.9f, 10.1f), D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(D2D1::ArcSegment(g.At(12.3f, 11.45f), D2D1::SizeF(1.6f * g.u, 1.6f * g.u), 0.0f,
                                  D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_LARGE));
    sink->AddLine(g.At(11.5f, 12.0f));
    sink->AddLine(g.At(11.5f, 13.0f));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (SUCCEEDED(sink->Close())) {
        g.brush->SetColor(kWhite);
        g.context->DrawGeometry(path.Get(), g.brush, 1.2f * g.u);
    }
    g.Disc(11.5f, 14.5f, 0.75f, kWhite);
}

void PaintVolume(const Glyph& g, const SystemStatus& status) noexcept {
    const bool silent = status.muted || !status.hasAudio;
    // Zéro à trois ondes selon le niveau. Le haut-parleur se recentre quand il y a
    // moins d'ondes.
    const int waves =
        silent || status.volume == 0 ? 0 : 1 + std::min(2, status.volume * 3 / 101);
    Glyph s = g;
    if (!silent && waves < 2) {
        s.x0 += std::round((waves == 0 ? 4.0f : 2.0f) * g.u);
    }
    const D2D1_POINT_2F points[] = {{1.0f, 5.0f},  {3.0f, 5.0f},   {7.0f, 1.0f},
                                    {7.0f, 15.0f}, {3.0f, 11.0f}, {1.0f, 11.0f}};
    const ComPtr<ID2D1PathGeometry> speaker =
        s.Shape(points, static_cast<UINT>(std::size(points)));
    if (!speaker) {
        return;
    }
    ComPtr<ID2D1StrokeStyle> round;
    g.factory->CreateStrokeStyle(
        D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                    D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
        nullptr, 0, &round);
    s.Outline([&] {
        g.context->FillGeometry(speaker.Get(), g.brush);
        g.context->DrawGeometry(speaker.Get(), g.brush, 2.0f * g.line, round.Get());
    });
    g.brush->SetColor(kWhite);
    g.context->FillGeometry(speaker.Get(), g.brush);
    s.Box(2.0f, 5.0f, 3.0f, 11.0f, kGray);

    if (silent) {
        // Pastille rouge : sens interdit (son coupé) ou croix (aucune sortie).
        s.Disc(11.0f, 11.0f, 5.0f, D2D1::ColorF(0.42f, 0.0f, 0.0f, 0.55f));
        s.Disc(11.0f, 11.0f, 4.5f, D2D1::ColorF(0.96f, 0.08f, 0.05f));
        if (status.muted && status.hasAudio) {
            s.Disc(11.0f, 11.0f, 2.9f, kWhite);
            s.Stroke(8.6f, 8.6f, 13.4f, 13.4f, 1.5f, D2D1::ColorF(0.93f, 0.02f, 0.02f));
        } else {
            s.Stroke(9.0f, 9.0f, 13.0f, 13.0f, 1.6f, kWhite);
            s.Stroke(13.0f, 9.0f, 9.0f, 13.0f, 1.6f, kWhite);
        }
        return;
    }
    // Ondes : un arc blanc, doublé d'un arc sombre du côté extérieur. À trois ondes,
    // la première n'est qu'un point contre le haut-parleur.
    const float shift = waves == 2 ? -1.0f : 0.0f;
    if (waves == 3) {
        s.Box(8.0f, 7.0f, 9.0f, 9.0f, White(0.64f));
        s.Box(9.0f, 7.0f, 10.0f, 9.0f, Black(0.36f));
    }
    const auto wave = [&](float radius, float reach) {
        s.Arc(8.2f + shift, 8.0f, radius + 1.0f, reach + 0.7f, 1.0f, Black(kRimAlpha));
        s.Arc(8.2f + shift, 8.0f, radius, reach, 1.15f, White(0.94f));
    };
    if (waves >= 1) {
        wave(3.4f, 2.8f);
    }
    if (waves >= 2) {
        wave(6.25f, 4.8f);
    }
}

// `lit` : barres allumées, de 0 à 5. Une barre éteinte garde le contour des autres,
// sur un fond plus transparent et sous un voile blanc qui se renforce vers le bas.
// `unknown` : force inconnue, un « ? » en bas à droite.
void PaintWireless(const Glyph& g, int lit, bool unknown) noexcept {
    const auto bars = [&g](int from, int to, const auto& paint) {
        for (int i = from; i < to; ++i) {
            const float x = 1.0f + 3.0f * static_cast<float>(i);
            paint(x, 11.0f - 2.0f * static_cast<float>(i), x + 2.0f, 13.0f);
        }
    };
    g.Outline([&] {
        bars(0, kSignalBars, [&g](float l, float t, float r, float b) { g.Rim(l, t, r, b, 0.0f); });
        g.context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        bars(lit, kSignalBars, [&g](float l, float t, float r, float b) {
            g.Box(l, t, r, b, Black(0.6f));
        });
        g.context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    });
    bars(0, lit, [&g](float l, float t, float r, float b) { g.Box(l, t, r, b, kWhite); });
    const D2D1_GRADIENT_STOP veil[] = {
        {0.05f, White(0.122f)}, {0.15f, White(0.137f)}, {0.35f, White(0.192f)},
        {0.95f, White(0.384f)},
    };
    if (const auto light = VerticalGradient(g.context, g.Y(3.0f), g.Y(13.0f), veil)) {
        bars(lit, kSignalBars, [&](float l, float t, float r, float b) {
            g.context->FillRectangle(D2D1::RectF(g.X(l), g.Y(t), g.X(r), g.Y(b)), light.Get());
        });
    }
    if (unknown) {
        PaintQuestionBadge(g);
    }
}

// Écran sur pied, une prise de câble devant.
void PaintWired(const Glyph& g, bool connected) noexcept {
    g.Outline([&g] {
        g.Rim(5.0f, 3.0f, 15.0f, 13.0f, 1.4f);
        g.Rim(5.0f, 14.0f, 13.0f, 15.0f, 1.4f);
        // La dalle est plus transparente que le contour.
        g.context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        g.Box(5.0f, 4.0f, 14.0f, 12.0f, Black(0.6f));
        g.context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    });
    g.Box(5.0f, 3.0f, 15.0f, 4.0f, kWhite);
    g.Box(14.0f, 4.0f, 15.0f, 12.0f, kWhite);
    g.Box(4.0f, 12.0f, 15.0f, 13.0f, kWhite);
    g.Box(8.0f, 13.0f, 10.0f, 14.0f, kWhite);
    g.Box(5.0f, 14.0f, 13.0f, 15.0f, kWhite);
    // Reflet de la dalle, coupé en biais.
    const D2D1_GRADIENT_STOP sheen[] = {
        {0.10f, White(0.40f)}, {0.30f, White(0.243f)}, {0.50f, White(0.157f)},
        {0.70f, White(0.11f)}, {0.90f, White(0.06f)},
    };
    const D2D1_POINT_2F corner[] = {{5.0f, 4.0f}, {14.0f, 4.0f}, {14.0f, 6.2f}, {5.0f, 9.2f}};
    const auto shape = g.Shape(corner, static_cast<UINT>(std::size(corner)));
    if (const auto light = VerticalGradient(g.context, g.Y(4.0f), g.Y(9.0f), sheen);
        light && shape) {
        g.context->FillGeometry(shape.Get(), light.Get());
    }

    g.Outline([&g] {
        g.Rim(1.0f, 2.0f, 6.0f, 7.0f, 1.4f);
        g.Rim(3.0f, 1.0f, 4.0f, 2.0f, 1.4f);
        g.Rim(3.0f, 7.0f, 4.0f, 15.0f, 0.0f);
    });
    g.Box(1.0f, 2.0f, 6.0f, 7.0f, kWhite);
    g.Box(2.0f, 2.0f, 5.0f, 6.0f, kGray);
    g.Box(3.0f, 1.0f, 4.0f, 5.0f, kWhite);
    g.Box(3.0f, 7.0f, 4.0f, 9.0f, kGray);
    g.Cable(3.0f, 4.0f, 9.0f);

    if (!connected) {
        const D2D1_COLOR_F red = D2D1::ColorF(0.918f, 0.008f, 0.008f);
        g.Stroke(7.2f, 7.2f, 15.8f, 15.8f, 1.8f, red);
        g.Stroke(15.8f, 7.2f, 7.2f, 15.8f, 1.8f, red);
    }
}

void PaintBattery(const Glyph& grid, const SystemStatus& status) noexcept {
    Glyph g = grid;
    if (!status.charging) {
        // Sur secteur, la prise occupe la droite de la grille. Seule, la batterie se
        // recentre ; s'il reste un nombre impair de pixels, elle penche à droite,
        // comme sous Windows 7.
        const float width = g.X(10.0f) - g.X(1.0f);
        const float left = std::ceil(std::round(8.0f * g.u) - width / 2.0f);
        g.x0 += left - (g.X(1.0f) - g.x0);
    }
    g.Outline([&g] {
        g.Rim(1.0f, 3.0f, 10.0f, 14.0f, 1.0f);
        g.Rim(2.0f, 2.0f, 9.0f, 15.0f, 1.0f);
        g.Rim(4.0f, 1.0f, 7.0f, 2.0f, 1.0f);
    });
    g.Box(4.0f, 1.0f, 7.0f, 2.0f, kWhite);
    g.Box(2.0f, 2.0f, 9.0f, 3.0f, kWhite);
    g.Box(1.0f, 3.0f, 2.0f, 14.0f, kWhite);
    g.Box(9.0f, 3.0f, 10.0f, 14.0f, kWhite);
    g.Box(2.0f, 14.0f, 9.0f, 15.0f, kWhite);
    const float level = static_cast<float>(std::clamp(status.battery, 0, 100)) / 100.0f;
    if (level > 0.0f) {
        g.Box(3.0f, 13.0f - std::max(1.0f, 9.0f * level), 8.0f, 13.0f, kWhite);
    }
    if (!status.charging) {
        return;
    }
    // Sur secteur : une prise et son câble, devant la batterie.
    g.Outline([&g] {
        g.Rim(8.0f, 1.0f, 9.0f, 4.0f, 0.0f);
        g.Rim(11.0f, 1.0f, 12.0f, 4.0f, 0.0f);
        g.Rim(6.0f, 4.0f, 14.0f, 5.0f, 1.0f);
        g.Rim(7.0f, 5.0f, 13.0f, 9.0f, 1.4f);
        g.Rim(9.0f, 9.0f, 11.0f, 15.0f, 0.0f);
    });
    g.Box(8.0f, 1.0f, 9.0f, 4.0f, kWhite);
    g.Box(11.0f, 1.0f, 12.0f, 4.0f, kWhite);
    g.brush->SetColor(kWhite);
    g.context->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(g.X(7.0f), g.Y(5.0f), g.X(13.0f), g.Y(10.0f)),
                          1.6f * g.u, 1.6f * g.u),
        g.brush);
    g.Box(6.0f, 4.0f, 14.0f, 5.0f, kWhite);
    g.Box(7.0f, 5.0f, 13.0f, 6.0f, kGray);
    g.Box(9.0f, 10.0f, 11.0f, 11.0f, kGray);
    g.Cable(9.0f, 11.0f, 11.0f);
}

// Flèche : un petit triangle en escalier net, du blanc au gris bleuté, cerné d'une
// ombre plus dense en dessous. Dessinée ligne de pixels par ligne de pixels.
void PaintArrow(ID2D1DeviceContext* context, ID2D1SolidColorBrush* brush, float centerX,
                float top, float u) noexcept {
    const auto span = [&](float y, float half, const D2D1_COLOR_F& color) {
        if (half < 0.0f) {
            return;
        }
        brush->SetColor(color);
        context->FillRectangle(
            D2D1::RectF(centerX - half, top + y, centerX + half + 1.0f, top + y + 1.0f), brush);
    };
    const int rows = static_cast<int>(std::lround(4.0f * u));
    for (int row = -1; row < rows; ++row) {
        const auto half = static_cast<float>(row);
        const auto y = static_cast<float>(row);
        for (const float side : {-1.0f, 1.0f}) {
            for (const float away : {1.0f, 2.0f}) {
                const float x = centerX + side * (half + away);
                if (half + away == 0.0f && side > 0.0f) {
                    continue;  // la pointe : un seul pixel au milieu
                }
                brush->SetColor(Black(away == 1.0f ? 0.24f : 0.13f));
                context->FillRectangle(D2D1::RectF(x, top + y, x + 1.0f, top + y + 1.0f),
                                       brush);
            }
        }
        const float t = rows > 1 ? static_cast<float>(row) / static_cast<float>(rows - 1) : 0.0f;
        // 255 en haut, 250, 229 puis 212 en bas, un peu plus bleu à mesure.
        const float shade = 1.0f - 0.17f * std::pow(std::max(t, 0.0f), 1.5f);
        span(y, half, D2D1::ColorF(shade, shade + 0.02f * t, shade + 0.045f * t));
    }
    const float base = static_cast<float>(rows);
    span(base, base, Black(0.19f));
    span(base, base - 1.0f, Black(0.27f));
    span(base, base - 2.0f, Black(0.17f));
    span(base + 1.0f, base - 1.0f, Black(0.10f));
}

// Halo sombre et diffus sous un symbole survolé ou enfoncé : le symbole est tracé
// dans une liste de commandes, sa silhouette floutée est peinte en dessous. Au repos,
// comme sous Windows 7, le symbole n'a que son contour net.
constexpr float kGlyphShadowSigma = 1.6f;  // unités
constexpr float kGlyphShadowAlpha = 0.85f;

// `passes` : nombre de couches d'ombre dense (flèche enfoncée).
// `hover` : force d'un halo noir supplémentaire, très léger et diffus (survol).
template <typename Paint>
void PaintWithHalo(ID2D1DeviceContext* context, float u, const Paint& paint,
                   int passes, float hover) noexcept {
    if (passes == 0 && hover <= 0.0f) {
        paint();
        return;
    }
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
    ComPtr<ID2D1Factory> factory;
    context->GetFactory(&factory);
    if (!factory || FAILED(context->CreateSolidColorBrush(White(1.0f), &brush))) {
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
        const float centerX = std::floor((box.left + box.right) * 0.5f);
        const float centerY = std::floor((box.top + box.bottom) * 0.5f);
        switch (v.item.kind) {
            case ZoneKind::Arrow:
                PaintWithHalo(
                    context, u,
                    [&] {
                        PaintArrow(context, brush.Get(), centerX - 1.0f,
                                   centerY - std::round(u), u);
                    },
                    v.pressed ? 1 : 0, 0.0f);  // enfoncée : halo noir
                break;
            case ZoneKind::SystemIcon: {
                // Grille de 16 unités, une unité sous le milieu de la barre.
                const Glyph glyph{context,
                                  factory.Get(),
                                  brush.Get(),
                                  u,
                                  std::max(1.0f, std::floor(u)),
                                  centerX - std::round(8.0f * u),
                                  centerY - std::round(7.0f * u)};
                PaintWithHalo(
                    context, u,
                    [&] {
                        if (v.system == SystemIconKind::Volume) {
                            PaintVolume(glyph, visual.status);
                        } else if (v.system == SystemIconKind::Battery) {
                            PaintBattery(glyph, visual.status);
                        } else if (visual.status.network == NetworkKind::Wireless) {
                            const int bars = visual.status.signalBars;
                            PaintWireless(glyph, std::clamp(bars, 0, kSignalBars), bars < 0);
                        } else if (visual.status.network == NetworkKind::Connecting) {
                            PaintWireless(glyph,
                                          std::clamp(visual.connectingBars, 0, kSignalBars),
                                          false);
                        } else {
                            PaintWired(glyph, visual.status.network == NetworkKind::Wired);
                        }
                    },
                    0, v.hover ? 1.0f : 0.0f);
                break;
            }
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
