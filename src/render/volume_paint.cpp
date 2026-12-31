#include "render/volume_paint.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numbers>

#include "render/metrics.h"
#include "render/panel_canvas.h"

using Microsoft::WRL::ComPtr;

// Mesures dans une machine virtuelle Windows 7, au pixel (docs/volets.md) ; aucune image
// de Windows n'est reprise.
namespace seventaskbar {
namespace {

constexpr D2D1_COLOR_F kBlue = Hex(0x0066CC);
constexpr D2D1_COLOR_F kRail = Hex(0xB0B0B0);

// Bouton plat de Windows 7 : invisible au repos, gris survolé, creusé enfoncé.
void PaintFlatButton(const PanelCanvas& g, const Rect& dip, bool pressed) noexcept {
    const D2D1_RECT_F box =
        g.R(static_cast<float>(dip.left), static_cast<float>(dip.top),
            static_cast<float>(dip.right), static_cast<float>(dip.bottom));
    const float radius = 2.5f * g.line;
    const D2D1_RECT_F inside{box.left + g.line, box.top + g.line, box.right - g.line,
                             box.bottom - g.line};
    if (pressed) {
        const D2D1_GRADIENT_STOP fill[] = {
            {0.00f, Hex(0xF2F2F2)}, {0.42f, Hex(0xF2F2F2)}, {0.421f, Hex(0xECECEC)},
            {0.65f, Hex(0xF3F3F3)}, {1.00f, Hex(0xF3F3F3)},
        };
        if (const auto brush = VerticalGradient(g.context, box.top, box.bottom, fill)) {
            g.Rounded(box, radius, brush.Get());
        }
        // Ombre intérieure, en haut puis sur les côtés.
        constexpr float kTop[] = {0.32f, 0.21f, 0.12f, 0.08f, 0.055f, 0.035f, 0.02f, 0.01f};
        for (std::size_t i = 0; i < std::size(kTop); ++i) {
            const float y = inside.top + static_cast<float>(i) * g.line;
            g.brush->SetColor(Hex(0, kTop[i]));
            g.context->FillRectangle({inside.left, y, inside.right, y + g.line}, g.brush.Get());
        }
        constexpr float kSide[] = {0.20f, 0.065f};
        for (std::size_t i = 0; i < std::size(kSide); ++i) {
            const float x = static_cast<float>(i) * g.line;
            g.brush->SetColor(Hex(0, kSide[i]));
            g.context->FillRectangle(
                {inside.left + x, inside.top, inside.left + x + g.line, inside.bottom},
                g.brush.Get());
            g.context->FillRectangle(
                {inside.right - x - g.line, inside.top, inside.right - x, inside.bottom},
                g.brush.Get());
        }
        g.Border(box, radius, Hex(0x595959));
        return;
    }
    const D2D1_GRADIENT_STOP fill[] = {
        {0.00f, Hex(0xFFFFFF)}, {0.15f, Hex(0xF9F9F9)}, {0.28f, Hex(0xF4F4F4)},
        {0.40f, Hex(0xF4F4F4)}, {0.401f, Hex(0xE6E6E6)}, {0.60f, Hex(0xEFEFEF)},
        {0.80f, Hex(0xF9F9F9)}, {1.00f, Hex(0xFFFFFF)},
    };
    if (const auto brush = VerticalGradient(g.context, box.top, box.bottom, fill)) {
        g.Rounded(box, radius, brush.Get());
    }
    g.Border({inside.left, inside.top, inside.right, inside.bottom}, 1.5f * g.line,
             Hex(0xFFFFFF, 0.8f));
    g.Border(box, radius, Hex(0xB2B2B2));
}

// Enceinte grise en perspective : façade, haut-parleur et côté clair. Dessin original,
// d'après l'allure de celle de Windows 7 ; les reflets suivent ceux relevés sur elle.
// Grille de 26 sur 31 unités.
class SpeakerPainter {
public:
    SpeakerPainter(const PanelCanvas& canvas, float x, float y) noexcept
        : g(canvas), x0(x), y0(y) {}

    void Paint() const noexcept {
        Ground();
        Side();
        Front();
        // Le haut-parleur suit la perspective de la façade : il descend vers la droite.
        D2D1_MATRIX_3X2_F previous;
        g.context->GetTransform(&previous);
        const float middle = P(9.0f, 0.0f).x;
        const D2D1_MATRIX_3X2_F lean{1.0f, kLean, 0.0f, 1.0f, 0.0f, -kLean * middle};
        g.context->SetTransform(lean * previous);
        Rings();
        Cone();
        g.context->SetTransform(previous);
        Dome();
    }

private:
    static constexpr float kLean = 0.07f;

    D2D1_POINT_2F P(float x, float y) const noexcept { return g.At(x0 + x, y0 + y); }

    void Oval(float x, float y, float rx, float ry, ID2D1Brush* fill) const noexcept {
        if (fill) {
            g.context->FillEllipse(D2D1::Ellipse(P(x, y), rx * g.u, ry * g.u), fill);
        }
    }
    // Tache ovale qui s'efface vers ses bords.
    void Glow(float x, float y, float rx, float ry, std::uint32_t rgb,
              float alpha) const noexcept {
        const D2D1_GRADIENT_STOP stops[] = {
            {0.0f, Hex(rgb, alpha)}, {0.5f, Hex(rgb, alpha * 0.62f)}, {1.0f, Hex(rgb, 0.0f)}};
        Oval(x, y, rx, ry,
             RadialGradient(g.context, P(x, y), rx * g.u, ry * g.u, stops).Get());
    }
    // Arc d'ovale, en degrés dans le sens des aiguilles d'une montre depuis la droite.
    void Arc(float x, float y, float rx, float ry, float from, float to, float width,
             const D2D1_COLOR_F& color) const noexcept {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(g.factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
            return;
        }
        const auto at = [&](float degrees) {
            const float a = degrees * std::numbers::pi_v<float> / 180.0f;
            return P(x + rx * std::cos(a), y + ry * std::sin(a));
        };
        sink->BeginFigure(at(from), D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddArc({at(to), {rx * g.u, ry * g.u}, 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                      to - from > 180.0f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (SUCCEEDED(sink->Close())) {
            g.brush->SetColor(color);
            g.context->DrawGeometry(path.Get(), g.brush.Get(), width * g.u);
        }
    }
    // Dessine `paint` à l'intérieur de `shape` seulement.
    template <typename Draw>
    void Inside(ID2D1Geometry* shape, const Draw& draw) const noexcept {
        ComPtr<ID2D1Layer> layer;
        if (shape && SUCCEEDED(g.context->CreateLayer(&layer))) {
            g.context->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), shape), layer.Get());
            draw();
            g.context->PopLayer();
        }
    }

    // Ombre au sol, à droite.
    void Ground() const noexcept {
        const D2D1_GRADIENT_STOP stops[] = {{0.0f, Hex(0x303030, 0.42f)},
                                            {0.35f, Hex(0x303030, 0.17f)},
                                            {1.0f, Hex(0x303030, 0.0f)}};
        const D2D1_POINT_2F floor[] = {P(21.0f, 31.0f), P(25.6f, 20.8f), P(31.5f, 20.8f),
                                       P(26.0f, 27.0f)};
        g.Fill(floor, g.Linear(P(24.0f, 26.5f), P(30.0f, 22.0f), stops).Get());
    }

    // Côté droit bombé : arête grise, chant clair, puis deux zones claires autour d'une
    // tache bleutée.
    void Side() const noexcept {
        const D2D1_POINT_2F outline[] = {P(20.0f, 1.6f),  P(22.0f, 0.9f), P(23.6f, 2.8f),
                                         P(25.0f, 5.0f),  P(26.0f, 8.0f), P(26.0f, 21.5f),
                                         P(25.6f, 24.5f), P(24.0f, 28.0f), P(22.0f, 30.6f),
                                         P(20.0f, 30.9f)};
        const auto shape = g.Polygon(outline, static_cast<UINT32>(std::size(outline)));
        if (!shape) {
            return;
        }
        const D2D1_GRADIENT_STOP body[] = {{0.0f, Hex(0xD9E3F0)}, {0.45f, Hex(0xE2ECF9)},
                                           {0.72f, Hex(0xF2F7FE)}, {1.0f, Hex(0xDCE8F8)}};
        if (const auto fill = g.Linear(P(22.0f, 0.0f), P(26.0f, 0.0f), body)) {
            g.context->FillGeometry(shape.Get(), fill.Get());
        }
        Inside(shape.Get(), [&] {
            Glow(22.8f, 14.8f, 2.4f, 6.5f, 0x93A1B8, 0.74f);
            Glow(23.6f, 8.0f, 1.6f, 3.0f, 0xFFFFFF, 0.75f);
            Glow(23.8f, 20.5f, 1.8f, 3.5f, 0xF6FBFF, 0.70f);
            const D2D1_GRADIENT_STOP edge[] = {
                {0.0f, Hex(0xC9C9C8)}, {0.12f, Hex(0xB9BABA)}, {0.32f, Hex(0xB4B6B6)},
                {0.52f, Hex(0x9A9D9D)}, {0.72f, Hex(0xBABCBC)}, {1.0f, Hex(0xCDD2D2)}};
            const D2D1_GRADIENT_STOP rim[] = {
                {0.0f, Hex(0xCFCFCF)}, {0.12f, Hex(0xE8E6E4)}, {0.32f, Hex(0xDADADC)},
                {0.52f, Hex(0xBBBBBC)}, {0.72f, Hex(0xDCDDE1)}, {0.92f, Hex(0xEDEFF2)},
                {1.0f, Hex(0xB0B2B0)}};
            if (const auto fill = VerticalGradient(g.context, P(0.0f, 1.0f).y,
                                                   P(0.0f, 31.0f).y, edge)) {
                g.context->FillRectangle(
                    {P(20.0f, 0.0f).x, P(0.0f, 0.0f).y, P(21.0f, 0.0f).x, P(0.0f, 31.5f).y},
                    fill.Get());
            }
            if (const auto fill = VerticalGradient(g.context, P(0.0f, 1.0f).y,
                                                   P(0.0f, 31.0f).y, rim)) {
                g.context->FillRectangle(
                    {P(21.0f, 0.0f).x, P(0.0f, 0.0f).y, P(22.0f, 0.0f).x, P(0.0f, 31.5f).y},
                    fill.Get());
            }
            // Dessous sombre, là où le côté rejoint le sol.
            g.brush->SetColor(Hex(0x5A5E66, 0.62f));
            g.context->DrawLine(P(22.0f, 30.4f), P(24.6f, 27.0f), g.brush.Get(), 1.5f * g.u);
            g.brush->SetColor(Hex(0x7F858F, 0.55f));
            g.context->DrawLine(P(24.6f, 27.0f), P(26.0f, 21.0f), g.brush.Get(), 1.1f * g.u);
        });
    }

    // Façade : plus sombre près de l'arête, à droite du haut-parleur, et en bas à gauche.
    void Front() const noexcept {
        // Le bas est légèrement bombé.
        const D2D1_POINT_2F corners[] = {P(0.0f, 0.0f),   P(20.0f, 2.3f), P(20.0f, 31.0f),
                                         P(13.0f, 29.5f), P(6.0f, 27.5f), P(0.0f, 25.2f)};
        const auto shape = g.Polygon(corners, static_cast<UINT32>(std::size(corners)));
        if (!shape) {
            return;
        }
        const D2D1_GRADIENT_STOP base[] = {{0.0f, Hex(0x788995)}, {0.5f, Hex(0x74858F)},
                                           {1.0f, Hex(0x7B8C99)}};
        if (const auto fill = g.Linear(P(2.0f, 1.0f), P(18.0f, 30.0f), base)) {
            g.context->FillGeometry(shape.Get(), fill.Get());
        }
        Inside(shape.Get(), [&] {
            Glow(19.6f, 14.8f, 5.0f, 13.0f, 0x1B282F, 0.66f);
            Glow(2.5f, 25.0f, 11.0f, 6.5f, 0x1F2D35, 0.62f);
            Glow(8.0f, 25.2f, 7.0f, 2.6f, 0x24323B, 0.22f);
            g.brush->SetColor(Hex(0x2E3D47, 0.34f));
            g.context->FillRectangle({P(19.0f, 0.0f).x, P(0.0f, 2.0f).y, P(20.0f, 0.0f).x,
                                      P(0.0f, 31.0f).y},
                                     g.brush.Get());
        });
        // Chant du dessus.
        const D2D1_GRADIENT_STOP top[] = {{0.0f, Hex(0x9AA3A9)}, {0.35f, Hex(0xC3C2C2)},
                                          {0.7f, Hex(0xC9CACA)}, {1.0f, Hex(0xD2D2D2)}};
        const D2D1_POINT_2F strip[] = {P(1.0f, 0.0f), P(9.0f, 0.0f), P(22.0f, 1.0f),
                                       P(20.0f, 2.4f)};
        g.Fill(strip, g.Linear(P(1.0f, 0.0f), P(21.0f, 0.0f), top).Get());
    }

    // Couronne extérieure bleutée, puis couronne claire. Leurs reflets sont des arcs.
    void Rings() const noexcept {
        g.brush->SetColor(Hex(0x33414A, 0.60f));
        Oval(9.7f, 14.8f, 8.3f, 10.4f, g.brush.Get());
        g.brush->SetColor(Hex(0xBCC6D5));
        Oval(9.2f, 14.3f, 8.2f, 10.2f, g.brush.Get());
        constexpr float kX = 9.2f;
        constexpr float kY = 14.3f;
        constexpr float kRx = 7.5f;
        constexpr float kRy = 9.5f;
        const auto shine = [&](float from, float to, std::uint32_t rgb, float alpha) {
            Arc(kX, kY, kRx, kRy, from, to, 1.35f, Hex(rgb, alpha));
        };
        shine(20.0f, 58.0f, 0xD6E3F8, 0.90f);
        shine(62.0f, 118.0f, 0xCBCFD8, 0.90f);
        shine(-14.0f, 14.0f, 0x9298A3, 0.85f);
        shine(-50.0f, -18.0f, 0xE2EDFF, 1.00f);
        shine(-84.0f, -54.0f, 0x92949E, 0.90f);
        shine(-112.0f, -86.0f, 0xAFB0BA, 0.90f);
        shine(-160.0f, -114.0f, 0xBACAE8, 0.90f);
        const D2D1_GRADIENT_STOP cream[] = {{0.0f, Hex(0xE9E6E3)}, {0.4f, Hex(0xDEDBD8)},
                                            {0.7f, Hex(0xD0CECD)}, {1.0f, Hex(0xD8D8D9)}};
        Oval(8.1f, 14.5f, 7.2f, 9.2f, g.Linear(P(3.0f, 6.0f), P(14.0f, 22.0f), cream).Get());
        const auto tint = [&](float from, float to, std::uint32_t rgb, float alpha) {
            Arc(8.1f, 14.5f, 6.6f, 8.6f, from, to, 1.2f, Hex(rgb, alpha));
        };
        tint(158.0f, 202.0f, 0xB9B3B1, 0.75f);
        tint(-78.0f, -40.0f, 0xB3ABA6, 0.80f);
        tint(62.0f, 112.0f, 0xC5BCB7, 0.80f);
    }

    // Cône métallique : des reflets en éventail autour du dôme.
    void Cone() const noexcept {
        const D2D1_ELLIPSE face = D2D1::Ellipse(P(7.9f, 14.5f), 6.1f * g.u, 8.1f * g.u);
        ComPtr<ID2D1EllipseGeometry> shape;
        if (FAILED(g.factory->CreateEllipseGeometry(face, &shape))) {
            return;
        }
        g.brush->SetColor(Hex(0xB8C0CB));
        g.context->FillEllipse(face, g.brush.Get());
        // Secteur, en degrés ; les bords fondus viennent de trois secteurs emboîtés.
        const auto fan = [&](float from, float to, std::uint32_t rgb, float alpha) {
            g.brush->SetColor(Hex(rgb, alpha / 3.0f));
            for (const float grow : {-3.0f, 0.0f, 3.0f}) {
                constexpr float kReach = 16.0f;
                const float a = (from - grow) * std::numbers::pi_v<float> / 180.0f;
                const float b = (to + grow) * std::numbers::pi_v<float> / 180.0f;
                const D2D1_POINT_2F corners[] = {
                    P(12.2f, 13.6f), P(12.2f + kReach * std::cos(a), 13.6f + kReach * std::sin(a)),
                    P(12.2f + kReach * std::cos(b), 13.6f + kReach * std::sin(b))};
                g.Fill(corners, g.brush.Get());
            }
        };
        Inside(shape.Get(), [&] {
            fan(168.0f, 183.0f, 0x000000, 0.11f);
            fan(189.0f, 210.0f, 0xFFFFFF, 0.15f);
            fan(222.0f, 262.0f, 0x101828, 0.075f);
            fan(136.0f, 152.0f, 0x101828, 0.055f);
            fan(98.0f, 131.0f, 0xFFFFFF, 0.19f);
            fan(62.0f, 97.0f, 0xFFFFFF, 0.30f);
            Glow(12.6f, 17.0f, 1.7f, 2.6f, 0xFFFFFF, 0.90f);
        });
    }

    // Petit dôme brillant.
    void Dome() const noexcept {
        g.brush->SetColor(Hex(0x9A9BA1, 0.55f));
        Oval(12.0f, 13.0f, 2.2f, 3.1f, g.brush.Get());
        const D2D1_GRADIENT_STOP steel[] = {{0.0f, Hex(0x8A8B90)}, {0.32f, Hex(0xC9C9CB)},
                                            {0.52f, Hex(0xB2B2B3)}, {0.72f, Hex(0x777778)},
                                            {1.0f, Hex(0x5B5A59)}};
        Oval(12.2f, 13.0f, 1.8f, 2.9f,
             VerticalGradient(g.context, P(0.0f, 10.0f).y, P(0.0f, 16.0f).y, steel).Get());
        Glow(13.3f, 14.4f, 1.5f, 2.1f, 0x454546, 0.80f);
        Glow(11.6f, 12.4f, 1.3f, 1.2f, 0xFFFFFF, 1.0f);
    }

    const PanelCanvas& g;
    float x0;
    float y0;
};

// Le haut-parleur de la barre, en bleu. Grille de 16 unités.
void PaintMuteGlyph(const PanelCanvas& g, float x0, float y0, bool muted) noexcept {
    const auto p = [&](float x, float y) { return g.At(x0 + x, y0 + y); };
    const D2D1_POINT_2F body[] = {p(1.0f, 5.5f),  p(1.5f, 5.0f),  p(2.8f, 5.0f), p(6.4f, 1.0f),
                                  p(7.0f, 1.0f),  p(7.0f, 15.0f), p(6.4f, 15.0f), p(2.8f, 11.0f),
                                  p(1.5f, 11.0f), p(1.0f, 10.5f)};
    g.brush->SetColor(kBlue);
    g.Fill(body, g.brush.Get());
    g.Box(x0 + 2.0f, y0 + 5.0f, x0 + 3.0f, y0 + 11.0f, Hex(0x003F8F));
    if (muted) {
        // Sens interdit, un peu plus sombre en bas à droite.
        const auto disc = [&](float radius, ID2D1Brush* brush) {
            if (brush) {
                g.context->FillEllipse(
                    D2D1::Ellipse(p(11.0f, 11.0f), radius * g.u, radius * g.u), brush);
            }
        };
        const D2D1_GRADIENT_STOP red[] = {{0.0f, Hex(0xD20000)}, {0.4f, Hex(0xFB1414)},
                                          {0.7f, Hex(0xF20000)}, {1.0f, Hex(0xA80808)}};
        disc(4.75f, g.Linear(p(7.5f, 7.0f), p(14.5f, 15.0f), red).Get());
        g.brush->SetColor(Hex(0xFFFFFF));
        disc(3.1f, g.brush.Get());
        g.brush->SetColor(Hex(0xEC0000));
        g.context->DrawLine(p(8.4f, 8.4f), p(13.6f, 13.6f), g.brush.Get(), 1.5f * g.u);
        return;
    }
    // Trois ondes : extrémité haute (symétrique en bas) et rayon.
    g.brush->SetColor(kBlue);
    constexpr struct {
        float x;
        float y;
        float radius;
    } kWaves[] = {{8.5f, 6.4f, 1.8f}, {10.4f, 4.4f, 4.1f}, {12.4f, 2.4f, 6.7f}};
    for (const auto& wave : kWaves) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(g.factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
            return;
        }
        sink->BeginFigure(p(wave.x, wave.y), D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddArc({p(wave.x, 16.0f - wave.y), {wave.radius * g.u, wave.radius * g.u}, 0.0f,
                      D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL});
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (SUCCEEDED(sink->Close())) {
            g.context->DrawGeometry(path.Get(), g.brush.Get(), 1.3f * g.u);
        }
    }
}

struct ThumbColors {
    std::uint32_t edge;
    std::uint32_t rim[4];   // liseré intérieur : haut, juste avant et après le milieu, bas
    std::uint32_t fill[4];
};
// Au repos (il a le clavier), survolé, et coupé (gris, à moitié transparent).
constexpr ThumbColors kThumbActive{
    0x3C7FB1, {0x41F7FD, 0x3DF1FD, 0x35E6FD, 0x30DAFB}, {0xE7F5FD, 0xDBF1FC, 0xBDE6FD, 0xAEDEF8}};
constexpr ThumbColors kThumbHover{
    0x3C7FB1, {0xFAFDFE, 0xF6FBFE, 0xEEF9FE, 0xE9F6FC}, {0xE7F5FD, 0xDBF1FC, 0xBDE6FD, 0xAEDEF8}};
constexpr ThumbColors kThumbGray{
    0x707070, {0xFCFCFC, 0xFAFAFA, 0xF6F6F6, 0xF3F3F3}, {0xF2F2F2, 0xECECEC, 0xDCDCDC, 0xD2D2D2}};

// Curseur en forme d'étiquette, pointe à droite, `top` : sa première ligne.
void PaintThumb(const PanelCanvas& g, float top, const ThumbColors& colors,
                float opacity) noexcept {
    // Contour rentré de `by` unités.
    const auto shape = [&](float by, float dx, float dy) {
        const float l = 29.0f + by + dx;
        const float t = top + by + dy;
        const float b = top + 10.0f - by + dy;
        const float shoulder = 42.2f - by * 0.4f + dx;
        const float tip = 47.2f - by * 1.42f + dx;
        const float c = by == 0.0f ? 1.0f : 0.0f;
        const D2D1_POINT_2F points[] = {g.At(l + c, t), g.At(shoulder, t),
                                        g.At(tip, (t + b) * 0.5f), g.At(shoulder, b),
                                        g.At(l + c, b), g.At(l, b - c), g.At(l, t + c)};
        return g.Polygon(points, static_cast<UINT32>(std::size(points)));
    };
    const auto stops = [](const std::uint32_t (&c)[4]) {
        struct {
            D2D1_GRADIENT_STOP list[4];
        } result{{{0.0f, Hex(c[0])}, {0.499f, Hex(c[1])}, {0.501f, Hex(c[2])}, {1.0f, Hex(c[3])}}};
        return result;
    };
    ComPtr<ID2D1Layer> layer;
    if (opacity < 1.0f) {
        if (FAILED(g.context->CreateLayer(&layer))) {
            return;
        }
        g.context->PushLayer(
            D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                  D2D1::IdentityMatrix(), opacity),
            layer.Get());
    }
    // Ombre courte, en bas à droite.
    for (const float d : {2.0f, 1.0f}) {
        if (const auto shadow = shape(0.0f, d * 0.75f, d)) {
            g.brush->SetColor(Hex(0, d == 1.0f ? 0.14f : 0.07f));
            g.context->FillGeometry(shadow.Get(), g.brush.Get());
        }
    }
    const auto outer = shape(0.0f, 0.0f, 0.0f);
    const auto rim = shape(1.0f, 0.0f, 0.0f);
    const auto inner = shape(2.0f, 0.0f, 0.0f);
    if (outer && rim && inner) {
        g.brush->SetColor(Hex(colors.edge));
        g.context->FillGeometry(outer.Get(), g.brush.Get());
        const float from = (top + 1.0f) * g.u;
        const float to = (top + 9.0f) * g.u;
        if (const auto fill = VerticalGradient(g.context, from, to, stops(colors.rim).list)) {
            g.context->FillGeometry(rim.Get(), fill.Get());
        }
        if (const auto fill =
                VerticalGradient(g.context, from + g.u, to - g.u, stops(colors.fill).list)) {
            g.context->FillGeometry(inner.Get(), fill.Get());
        }
    }
    if (opacity < 1.0f) {
        g.context->PopLayer();
    }
}

void PaintSlider(const PanelCanvas& g, const VolumeVisual& visual) noexcept {
    // Glissière et, dedans, le niveau du son : en gris tel qu'il est produit, en vert tel
    // qu'on l'entend, une fois le volume appliqué.
    constexpr float kTop = 76.0f;
    constexpr float kEnd = 192.0f;
    g.Box(31.0f, kTop, 36.0f, kTop + 1.0f, kRail);
    g.Box(31.0f, kTop, 32.0f, kEnd, kRail);
    g.Box(32.0f, kTop + 1.0f, 36.0f, kEnd, Hex(0xE7EAEA));
    g.Box(36.0f, kTop + 1.0f, 37.0f, kEnd, Hex(0xFDFDFD));
    g.Box(31.0f, kEnd, 37.0f, kEnd + 1.0f, Hex(0xB0B0B0, 0.10f));
    const float peak = visual.muted ? 0.0f : std::clamp(visual.peak, 0.0f, 1.0f);
    constexpr float kLevelEnd = 192.5f;
    constexpr float kLevelSpan = 114.0f;
    const auto level = [&](float height, const D2D1_COLOR_F& solid, ID2D1Brush* fill) {
        if (height <= 0.2f) {
            return;
        }
        const float top = (kLevelEnd - height) * g.u;
        const float bottom = kLevelEnd * g.u;
        ID2D1Brush* brush = fill;
        if (!brush) {
            g.brush->SetColor(solid);
            brush = g.brush.Get();
        }
        // Bords fondus d'un filet de chaque côté.
        brush->SetOpacity(0.55f);
        g.context->FillRectangle({g.X(32.0f), top, g.X(33.0f), bottom}, brush);
        g.context->FillRectangle({g.X(36.0f), top, g.X(37.0f), bottom}, brush);
        brush->SetOpacity(1.0f);
        g.context->FillRectangle({g.X(33.0f), top, g.X(36.0f), bottom}, brush);
    };
    const float heard = peak * static_cast<float>(visual.volume) / 100.0f;
    level(peak * kLevelSpan, Hex(0xC3C5C5), nullptr);
    const D2D1_GRADIENT_STOP green[] = {{0.0f, Hex(0x33FF33)}, {0.18f, Hex(0x33FF33)},
                                        {1.0f, Hex(0x339833)}};
    if (const auto fill = VerticalGradient(g.context, 78.5f * g.u, kLevelEnd * g.u, green)) {
        level(heard * kLevelSpan, {}, fill.Get());
    }
    // Repères à 100, 50 et 0, puis le coin gris-bleu qui s'évase vers le haut.
    const auto tick = [&](float y, float end, std::uint32_t color) {
        g.brush->SetColor(Hex(color));
        g.context->FillRectangle({37.0f * g.u, y * g.u, end * g.u, (y + 1.0f) * g.u},
                                 g.brush.Get());
    };
    tick(77.5f, 53.8f, 0xCFCFCF);
    tick(134.25f, 53.8f, 0xCFCFCF);
    tick(191.0f, 53.8f, 0xCFCFCF);
    const D2D1_POINT_2F wedge[] = {g.At(37.5f, 77.0f), g.At(49.7f, 77.0f), g.At(38.7f, 192.0f),
                                   g.At(37.5f, 192.0f)};
    g.brush->SetColor(Hex(0xD5DFE5));
    g.Fill(wedge, g.brush.Get());

    const float top =
        std::round((static_cast<float>(VolumeY(visual.volume)) - 5.0f) * g.u) / g.u;
    if (visual.muted) {
        PaintThumb(g, top, kThumbGray, 0.5f);
    } else {
        PaintThumb(g, top, visual.onThumb && !visual.dragging ? kThumbHover : kThumbActive, 1.0f);
    }
}

}  // namespace

void PaintVolumePanel(ID2D1DeviceContext* context, const VolumeVisual& visual,
                      PanelText& text) noexcept {
    PaintAeroPanel(context, visual.style, kVolumePanelDip);
    const PanelCanvas g(context, visual.style.dpi, LineWidth(visual.style.dpi));
    if (!g.ready()) {
        return;
    }
    const auto button = [&](VolumePart part, const Rect& box) {
        const bool pressed = visual.pressed == part;
        // Enfoncé ailleurs, un bouton ne réagit pas au survol.
        if (visual.hover == part && (pressed || visual.pressed == VolumePart::None)) {
            PaintFlatButton(g, box, pressed);
        }
    };
    button(VolumePart::Device, kVolumeDeviceDip);
    button(VolumePart::Mute, kVolumeMuteDip);
    SpeakerPainter(g, 26.0f, 23.0f).Paint();
    PaintSlider(g, visual);
    PaintMuteGlyph(g, 34.0f, 213.0f, visual.muted);
    text.Draw(context, visual.mixer, g.R(8.0f, 268.0f, 76.0f, 284.0f), visual.style.dpi, kBlue,
              PanelAlign::Center, visual.hover == VolumePart::Mixer);
}

void PaintVolumeBubble(ID2D1DeviceContext* context, int volume, int dpi,
                       PanelText& text) noexcept {
    const PanelCanvas g(context, dpi, LineWidth(dpi));
    if (!g.ready()) {
        return;
    }
    const auto width = static_cast<float>(VolumeBubbleWidthDip(volume));
    const auto height = static_cast<float>(kVolumeBubbleHeightDip);
    // Ombre franche des infobulles, en quatre marches.
    constexpr float kShadow[] = {0.045f, 0.12f, 0.19f, 0.17f};
    for (std::size_t i = 0; i < std::size(kShadow); ++i) {
        const float d = 4.0f - static_cast<float>(i);
        g.brush->SetColor(Hex(0, kShadow[i]));
        g.Rounded(g.R(4.0f, 4.0f, width + d, height + d), 2.0f * g.line, g.brush.Get());
    }
    const D2D1_RECT_F box = g.R(0.0f, 0.0f, width, height);
    const D2D1_GRADIENT_STOP fill[] = {{0.0f, Hex(0xFFFFFF)}, {0.25f, Hex(0xFEFEFF)},
                                       {1.0f, Hex(0xE4E5F0)}};
    if (const auto brush = VerticalGradient(context, box.top, box.bottom, fill)) {
        g.Rounded(box, 2.0f * g.line, brush.Get());
    }
    g.Border(box, 2.0f * g.line, Hex(0x767676));
    try {
        text.Draw(context, std::to_wstring(volume), g.R(0.0f, 2.0f, width, 18.0f), dpi,
                  Hex(0x575757), PanelAlign::Center);
    } catch (...) {
    }
}

}  // namespace seventaskbar
