#include "render/volume_paint.h"

#include <algorithm>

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
// d'après l'allure de celle de Windows 7. Grille de 30 unités.
void PaintSpeaker(const PanelCanvas& g, float x0, float y0) noexcept {
    const auto p = [&](float x, float y) { return g.At(x0 + x, y0 + y); };
    // Ombre au sol.
    const D2D1_GRADIENT_STOP ground[] = {{0.0f, Hex(0x40444A, 0.45f)}, {1.0f, Hex(0x40444A, 0.0f)}};
    const D2D1_POINT_2F floor[] = {p(20.5f, 30.8f), p(25.5f, 22.5f), p(31.5f, 21.0f),
                                   p(25.5f, 26.5f)};
    g.Fill(floor, g.Linear(p(22.0f, 27.5f), p(29.0f, 22.0f), ground).Get());
    // Côté droit, bombé.
    const D2D1_GRADIENT_STOP side[] = {
        {0.0f, Hex(0xBDBDBF)},  {0.14f, Hex(0xEDEDEE)}, {0.32f, Hex(0xC9D0DA)},
        {0.60f, Hex(0xDCE7F6)}, {0.85f, Hex(0xF1F6FD)}, {1.0f, Hex(0xDDE8F8)},
    };
    const D2D1_POINT_2F right[] = {p(20.0f, 1.8f),  p(21.8f, 1.0f), p(24.0f, 3.2f),
                                   p(26.0f, 7.5f),  p(26.0f, 23.0f), p(24.6f, 27.0f),
                                   p(21.2f, 30.9f), p(20.0f, 30.9f)};
    g.Fill(right, g.Linear(p(20.0f, 14.0f), p(26.0f, 14.0f), side).Get());
    g.brush->SetColor(Hex(0x6B6E73, 0.6f));
    g.context->DrawLine(p(21.4f, 30.5f), p(25.6f, 24.5f), g.brush.Get(), 0.9f * g.u);
    // Façade et son arête du haut.
    const D2D1_GRADIENT_STOP front[] = {
        {0.0f, Hex(0x73848F)}, {0.40f, Hex(0x6A7B87)}, {0.72f, Hex(0x5F6F7B)},
        {1.0f, Hex(0x7E8F9A)},
    };
    const D2D1_POINT_2F face[] = {p(0.0f, 0.0f), p(20.0f, 2.3f), p(20.0f, 30.8f), p(0.0f, 25.2f)};
    g.Fill(face, g.Linear(p(0.0f, 0.0f), p(20.0f, 30.0f), front).Get());
    const D2D1_POINT_2F top[] = {p(0.0f, 0.0f), p(9.0f, 0.0f), p(21.8f, 1.2f), p(20.0f, 2.5f)};
    g.brush->SetColor(Hex(0xCFD2D4));
    g.Fill(top, g.brush.Get());
    const D2D1_GRADIENT_STOP edge[] = {{0.0f, Hex(0x2F3C45, 0.0f)}, {1.0f, Hex(0x2F3C45, 0.55f)}};
    const D2D1_POINT_2F shade[] = {p(16.0f, 2.0f), p(20.0f, 2.4f), p(20.0f, 24.0f),
                                   p(16.0f, 24.0f)};
    g.Fill(shade, g.Linear(p(17.0f, 14.0f), p(20.0f, 14.0f), edge).Get());
    // Haut-parleur : ombre, couronne bleutée, couronne claire, cône, dôme.
    const auto disc = [&](float x, float y, float rx, float ry, ID2D1Brush* fill) {
        if (fill) {
            g.context->FillEllipse(D2D1::Ellipse(p(x, y), rx * g.u, ry * g.u), fill);
        }
    };
    g.brush->SetColor(Hex(0x26333C, 0.55f));
    disc(9.9f, 14.9f, 8.3f, 10.5f, g.brush.Get());
    const D2D1_GRADIENT_STOP outer[] = {{0.0f, Hex(0xA9B6C4)}, {0.5f, Hex(0xCBD9EE)},
                                        {1.0f, Hex(0xC2D0E2)}};
    disc(9.2f, 14.2f, 8.3f, 10.0f, g.Linear(p(4.0f, 5.0f), p(16.0f, 22.0f), outer).Get());
    const D2D1_GRADIENT_STOP ring[] = {{0.0f, Hex(0xE2E4E5)}, {0.5f, Hex(0xE9E7E4)},
                                       {1.0f, Hex(0xDAD9DA)}};
    disc(8.0f, 14.4f, 7.4f, 9.3f, g.Linear(p(3.0f, 5.0f), p(14.0f, 23.0f), ring).Get());
    const D2D1_GRADIENT_STOP cone[] = {{0.0f, Hex(0xCACFD7)}, {0.35f, Hex(0xB9C1CB)},
                                       {0.55f, Hex(0xAFB8C3)}, {1.0f, Hex(0xCED6E0)}};
    disc(7.8f, 14.4f, 6.5f, 8.3f, g.Linear(p(3.0f, 7.0f), p(12.0f, 23.0f), cone).Get());
    const D2D1_GRADIENT_STOP dome[] = {{0.0f, Hex(0xF6F6F6)}, {0.40f, Hex(0xBDBDBE)},
                                       {1.0f, Hex(0x4C4C50)}};
    disc(12.0f, 13.0f, 1.9f, 2.9f,
         RadialGradient(g.context, p(11.5f, 11.9f), 3.0f * g.u, 4.0f * g.u, dome).Get());
}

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
    PaintSpeaker(g, 26.0f, 23.0f);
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
