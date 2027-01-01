#include "render/aero_panel.h"

#include <d2d1effects.h>

#include <algorithm>

#include "core/panel_layout.h"
#include "render/metrics.h"
#include "render/panel_canvas.h"
#include "render/window_frame.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr D2D1_COLOR_F White(float alpha) noexcept { return {1.0f, 1.0f, 1.0f, alpha}; }

// Verre de Windows 7 : part du fond flouté, part de la couleur selon la luminosité de ce
// fond, part fixe de la couleur. Retrouve les couleurs relevées à une unité près.
constexpr float kBehindShare = 0.49f;
constexpr float kGlowShare = 0.43f;
constexpr float kColorShare = 0.08f;

ComPtr<ID2D1Brush> GlassBrush(ID2D1DeviceContext* context, const AeroPanelStyle& style,
                              const D2D1_RECT_F& window) noexcept {
    const D2D1_COLOR_F c = Hex(style.colorization);
    ComPtr<ID2D1Brush> result;
    ComPtr<ID2D1Effect> matrix;
    if (style.behind && SUCCEEDED(context->CreateEffect(CLSID_D2D1ColorMatrix, &matrix))) {
        // Chaque ligne : ce que donne un canal du fond (rouge, vert, bleu, opacité), puis
        // la part fixe.
        const auto row = [](float weight, const D2D1_COLOR_F& color, float r, float g, float b) {
            return D2D1_VECTOR_4F{kGlowShare * weight * color.r + r,
                                  kGlowShare * weight * color.g + g,
                                  kGlowShare * weight * color.b + b, 0.0f};
        };
        const D2D1_VECTOR_4F red = row(0.2126f, c, kBehindShare, 0.0f, 0.0f);
        const D2D1_VECTOR_4F green = row(0.7152f, c, 0.0f, kBehindShare, 0.0f);
        const D2D1_VECTOR_4F blue = row(0.0722f, c, 0.0f, 0.0f, kBehindShare);
        const D2D1_MATRIX_5X4_F values = D2D1::Matrix5x4F(
            red.x, red.y, red.z, 0.0f, green.x, green.y, green.z, 0.0f, blue.x, blue.y, blue.z,
            0.0f, 0.0f, 0.0f, 0.0f, 1.0f, kColorShare * c.r, kColorShare * c.g,
            kColorShare * c.b, 0.0f);
        matrix->SetInput(0, style.behind);
        matrix->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, values);
        ComPtr<ID2D1Image> image;
        ComPtr<ID2D1ImageBrush> brush;
        matrix->GetOutput(&image);
        if (SUCCEEDED(context->CreateImageBrush(
                image.Get(), D2D1::ImageBrushProperties(window), &brush))) {
            result = brush;
            return result;
        }
    }
    // Sans fond : la même part de couleur, à l'opacité moyenne du verre.
    ComPtr<ID2D1SolidColorBrush> plain;
    context->CreateSolidColorBrush({c.r, c.g, c.b, kColorShare + kGlowShare}, &plain);
    result = plain;
    return result;
}

// Reflet du cadre. Sur les côtés, il monte jusqu'à un quart de la hauteur, tombe d'un
// coup, puis s'éteint à distance fixe du haut ; en haut, il faiblit loin des coins.
void PaintSheen(const PanelCanvas& g, const Size& dip) noexcept {
    const auto width = static_cast<float>(dip.width);
    const auto height = static_cast<float>(dip.height);
    const float drop = 0.2595f * height;
    const D2D1_GRADIENT_STOP rise[] = {
        {0.0f, White(0.374f)},   {0.30f, White(0.378f)}, {0.45f, White(0.415f)},
        {0.61f, White(0.501f)},  {0.76f, White(0.638f)}, {0.91f, White(0.788f)},
        {1.0f, White(0.830f)},
    };
    constexpr float kEnd = 170.0f;
    const D2D1_GRADIENT_STOP fall[] = {
        {70.0f / kEnd, White(0.330f)},  {83.0f / kEnd, White(0.303f)},
        {93.0f / kEnd, White(0.279f)},  {103.0f / kEnd, White(0.239f)},
        {113.0f / kEnd, White(0.186f)}, {123.0f / kEnd, White(0.132f)},
        {133.0f / kEnd, White(0.079f)}, {143.0f / kEnd, White(0.041f)},
        {153.0f / kEnd, White(0.017f)}, {1.0f, White(0.0f)},
    };
    const auto up = VerticalGradient(g.context, 0.0f, drop * g.u, rise);
    const auto down = VerticalGradient(g.context, 0.0f, kEnd * g.u, fall);
    const float cut = g.Y(drop);
    const float frame = static_cast<float>(kPanelFrameDip);
    for (const float left : {0.0f, width - frame}) {
        const float l = g.X(left) + (left == 0.0f ? g.line : 0.0f);
        const float r = g.X(left + frame) - (left == 0.0f ? 0.0f : g.line);
        if (up && down) {
            g.context->FillRectangle({l, g.line, r, cut}, up.Get());
            g.context->FillRectangle({l, cut, r, g.Y(std::min(kEnd, height))}, down.Get());
        }
    }
    // Bord haut : le même dégradé depuis chaque coin, arrêté au milieu.
    constexpr float kReach = 172.5f;
    const D2D1_GRADIENT_STOP top[] = {
        {0.0f, White(0.374f)},           {25.0f / kReach, White(0.373f)},
        {65.0f / kReach, White(0.350f)}, {85.0f / kReach, White(0.334f)},
        {105.0f / kReach, White(0.297f)}, {125.0f / kReach, White(0.243f)},
        {145.0f / kReach, White(0.165f)}, {1.0f, White(0.060f)},
    };
    const float middle = g.X(width * 0.5f);
    const float bottom = g.Y(frame);
    const float right = g.X(width);
    if (const auto side = g.Linear({0.0f, 0.0f}, {kReach * g.u, 0.0f}, top)) {
        g.context->FillRectangle({g.X(frame), g.line, middle, bottom}, side.Get());
    }
    if (const auto side = g.Linear({right, 0.0f}, {right - kReach * g.u, 0.0f}, top)) {
        g.context->FillRectangle({middle, g.line, g.X(width - frame), bottom}, side.Get());
    }
}

}  // namespace

void PaintAeroPanel(ID2D1DeviceContext* context, const AeroPanelStyle& style,
                    const Size& dip) noexcept {
    const PanelCanvas g(context, style.dpi, LineWidth(style.dpi));
    if (!g.ready()) {
        return;
    }
    const auto width = static_cast<float>(dip.width);
    const auto height = static_cast<float>(dip.height);
    const D2D1_RECT_F window = g.R(0.0f, 0.0f, width, height);
    const ComPtr<ID2D1PathGeometry> outline =
        FrameGeometry(g.factory.Get(), window, kBlackLine, g.line);
    ComPtr<ID2D1Layer> layer;
    if (!outline || FAILED(context->CreateLayer(&layer))) {
        return;
    }
    // Le verre et son reflet s'arrêtent au milieu du filet noir.
    context->PushLayer(D2D1::LayerParameters(window, outline.Get()), layer.Get());
    if (const auto glass = GlassBrush(context, style, window)) {
        context->FillRectangle(window, glass.Get());
    }
    PaintSheen(g, dip);
    context->PopLayer();
    // Filets : noir et blanc dehors, blanc et gris foncé autour du panneau.
    const auto frame = static_cast<float>(kPanelFrameDip);
    const D2D1_RECT_F panel = g.R(frame, frame, width - frame, height - frame);
    g.brush->SetColor({0.0f, 0.0f, 0.0f, 0.8f});
    if (const auto black = FrameGeometry(g.factory.Get(), window, kBlackLine, g.line)) {
        context->DrawGeometry(black.Get(), g.brush.Get(), g.line);
    }
    g.brush->SetColor(White(0.8f));
    if (const auto white = FrameGeometry(g.factory.Get(), window, kWhiteLine, g.line)) {
        context->DrawGeometry(white.Get(), g.brush.Get(), g.line);
    }
    const auto grown = [&panel](float by) {
        return D2D1_RECT_F{panel.left - by, panel.top - by, panel.right + by, panel.bottom + by};
    };
    g.Border(grown(2.0f * g.line), 1.5f * g.line, White(0.564f));
    if (const auto glass = GlassBrush(context, style, window)) {
        // Le filet foncé recouvre le verre sans son reflet.
        const D2D1_RECT_F edge = grown(g.line);
        g.Rounded(edge, g.line, glass.Get());
        g.brush->SetColor({0.094f, 0.094f, 0.098f, 0.59f});
        g.Rounded(edge, g.line, g.brush.Get());
    }
    g.brush->SetColor(White(1.0f));
    context->FillRectangle(panel, g.brush.Get());
    // Bande du bas, sous un filet qui se fond en cinq lignes.
    const float top = height - frame - static_cast<float>(kPanelStripDip);
    g.Box(frame, top, width - frame, height - frame, Hex(0xF1F5FB));
    constexpr std::uint32_t kShade[] = {0xCCD9EA, 0xD9E3F0, 0xE8EEF7, 0xEDF2F9, 0xF0F4FA};
    for (std::size_t i = 0; i < std::size(kShade); ++i) {
        const float y = top + static_cast<float>(i);
        g.Box(frame, y, width - frame, y + 1.0f, Hex(kShade[i]));
    }
}

}  // namespace seventaskbar
