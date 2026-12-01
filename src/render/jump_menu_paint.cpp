#include "render/jump_menu_paint.h"

#include <d2d1effects.h>

#include <algorithm>
#include <cmath>

#include "render/flyout_paint.h"
#include "render/gradients.h"
#include "render/metrics.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr float kFontSizeDip = 12.0f;  // 9 pt

D2D1_RECT_F ToF(const Rect& r) noexcept {
    return D2D1::RectF(static_cast<float>(r.left), static_cast<float>(r.top),
                       static_cast<float>(r.right), static_cast<float>(r.bottom));
}

D2D1_RECT_F Inset(const D2D1_RECT_F& r, float by) noexcept {
    return D2D1::RectF(r.left + by, r.top + by, r.right - by, r.bottom - by);
}

D2D1_COLOR_F Rgb(float r, float g, float b, float a = 1.0f) noexcept {
    return D2D1::ColorF(r, g, b, a);
}

// Les pictogrammes sont décrits sur une grille de 16 × 16 posée sur `box`.
struct Grid {
    D2D1_RECT_F box;
    float unit;
    D2D1_POINT_2F P(float x, float y) const noexcept {
        return D2D1::Point2F(box.left + x * unit, box.top + y * unit);
    }
    D2D1_RECT_F R(float l, float t, float r, float b) const noexcept {
        return D2D1::RectF(box.left + l * unit, box.top + t * unit, box.left + r * unit,
                           box.top + b * unit);
    }
    float Y(float y) const noexcept { return box.top + y * unit; }
};

void FillRounded(ID2D1DeviceContext* context, const D2D1_RECT_F& r, float radius,
                 ID2D1Brush* fill, ID2D1SolidColorBrush* stroke, float line) noexcept {
    const D2D1_ROUNDED_RECT shape = D2D1::RoundedRect(r, radius, radius);
    if (fill) {
        context->FillRoundedRectangle(shape, fill);
    }
    if (stroke) {
        context->DrawRoundedRectangle(shape, stroke, line);
    }
}

// Punaise couchée, pointe à gauche : aiguille, collerette, corps et tête.
void PaintPin(ID2D1DeviceContext* context, const Grid& g, float line) noexcept {
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(Rgb(0.30f, 0.32f, 0.36f), &brush))) {
        return;
    }
    context->DrawLine(g.P(0.8f, 8.0f), g.P(5.6f, 8.0f), brush.Get(), line * 1.2f);
    const D2D1_GRADIENT_STOP metal[] = {
        {0.0f, Rgb(0.97f, 0.97f, 0.98f)},
        {0.45f, Rgb(0.76f, 0.78f, 0.82f)},
        {1.0f, Rgb(0.42f, 0.44f, 0.49f)},
    };
    brush->SetColor(Rgb(0.27f, 0.29f, 0.33f));
    // Collerette.
    if (const auto fill = VerticalGradient(context, g.Y(3.0f), g.Y(13.0f), metal)) {
        FillRounded(context, g.R(5.2f, 3.2f, 7.0f, 12.8f), g.unit * 0.8f, fill.Get(),
                    brush.Get(), line);
    }
    // Corps.
    if (const auto fill = VerticalGradient(context, g.Y(5.5f), g.Y(10.5f), metal)) {
        FillRounded(context, g.R(7.0f, 5.6f, 11.6f, 10.4f), g.unit * 0.6f, fill.Get(),
                    brush.Get(), line);
    }
    // Tête.
    if (const auto fill = VerticalGradient(context, g.Y(3.8f), g.Y(12.2f), metal)) {
        FillRounded(context, g.R(11.4f, 4.0f, 14.6f, 12.0f), g.unit * 1.4f, fill.Get(),
                    brush.Get(), line);
    }
    // Reflet sur le corps.
    brush->SetColor(Rgb(1.0f, 1.0f, 1.0f, 0.85f));
    context->DrawLine(g.P(7.6f, 6.7f), g.P(11.0f, 6.7f), brush.Get(), line);
}

// Petite fenêtre : corps clair, barre de titre bleue, contour.
void PaintWindowShape(ID2D1DeviceContext* context, const Grid& g, float l, float t, float r,
                      float b, float line) noexcept {
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(Rgb(0.98f, 0.99f, 1.0f), &brush))) {
        return;
    }
    const D2D1_RECT_F body = g.R(l, t, r, b);
    context->FillRectangle(body, brush.Get());
    const D2D1_GRADIENT_STOP title[] = {
        {0.0f, Rgb(0.55f, 0.74f, 0.95f)},
        {1.0f, Rgb(0.22f, 0.44f, 0.78f)},
    };
    if (const auto fill = VerticalGradient(context, g.Y(t), g.Y(t + 2.6f), title)) {
        context->FillRectangle(g.R(l, t, r, t + 2.6f), fill.Get());
    }
    brush->SetColor(Rgb(0.20f, 0.32f, 0.52f));
    context->DrawRectangle(Inset(body, line * 0.5f), brush.Get(), line);
}

void PaintMinimize(ID2D1DeviceContext* context, const Grid& g, float line) noexcept {
    PaintWindowShape(context, g, 1.5f, 2.5f, 14.5f, 13.5f, line);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(context->CreateSolidColorBrush(Rgb(0.16f, 0.24f, 0.38f), &brush))) {
        context->FillRectangle(g.R(4.5f, 10.0f, 11.5f, 11.6f), brush.Get());
    }
}

void PaintRestore(ID2D1DeviceContext* context, const Grid& g, float line) noexcept {
    PaintWindowShape(context, g, 5.0f, 1.5f, 15.0f, 10.0f, line);
    PaintWindowShape(context, g, 1.0f, 6.0f, 11.0f, 14.5f, line);
}

// Carré rouge à croix blanche.
void PaintClose(ID2D1DeviceContext* context, const Grid& g, float line) noexcept {
    const D2D1_RECT_F box = g.R(1.5f, 1.5f, 14.5f, 14.5f);
    const D2D1_GRADIENT_STOP red[] = {
        {0.0f, Rgb(0.93f, 0.55f, 0.47f)},
        {0.5f, Rgb(0.80f, 0.25f, 0.16f)},
        {1.0f, Rgb(0.64f, 0.13f, 0.08f)},
    };
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(Rgb(0.45f, 0.08f, 0.05f), &brush))) {
        return;
    }
    if (const auto fill = VerticalGradient(context, box.top, box.bottom, red)) {
        FillRounded(context, box, g.unit * 2.2f, fill.Get(), brush.Get(), line);
    }
    brush->SetColor(Rgb(1.0f, 1.0f, 1.0f, 0.45f));
    context->DrawRoundedRectangle(D2D1::RoundedRect(Inset(box, line), g.unit * 1.6f,
                                                    g.unit * 1.6f),
                                  brush.Get(), line);
    brush->SetColor(Rgb(1.0f, 1.0f, 1.0f));
    const float stroke = std::max(line * 1.5f, g.unit * 1.7f);
    context->DrawLine(g.P(5.2f, 5.2f), g.P(10.8f, 10.8f), brush.Get(), stroke);
    context->DrawLine(g.P(10.8f, 5.2f), g.P(5.2f, 10.8f), brush.Get(), stroke);
}

void PaintGlyph(ID2D1DeviceContext* context, const JumpMenuItemVisual& item,
                float line) noexcept {
    const D2D1_RECT_F box = ToF(item.glyph);
    const Grid grid{box, (box.right - box.left) / 16.0f};
    switch (item.glyphKind) {
        case JumpGlyph::AppIcon:
            if (item.appIcon) {
                context->DrawBitmap(item.appIcon, box, 1.0f,
                                    D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
            }
            break;
        case JumpGlyph::Pin:
            PaintPin(context, grid, line);
            break;
        case JumpGlyph::Unpin: {
            // La même punaise, inclinée : retirée du panneau.
            D2D1_MATRIX_3X2_F previous;
            context->GetTransform(&previous);
            const D2D1_POINT_2F center =
                D2D1::Point2F((box.left + box.right) * 0.5f, (box.top + box.bottom) * 0.5f);
            context->SetTransform(D2D1::Matrix3x2F::Rotation(-40.0f, center) * previous);
            PaintPin(context, grid, line);
            context->SetTransform(previous);
            break;
        }
        case JumpGlyph::Minimize:
            PaintMinimize(context, grid, line);
            break;
        case JumpGlyph::Restore:
            PaintRestore(context, grid, line);
            break;
        case JumpGlyph::Close:
            PaintClose(context, grid, line);
            break;
    }
}

// Entrée survolée : pastille bleu clair à bord bleu et filet intérieur blanc.
void PaintHover(ID2D1DeviceContext* context, const D2D1_RECT_F& row, float line,
                bool pressed = false) noexcept {
    const D2D1_RECT_F shape = Inset(row, line * 0.5f);
    const float radius = line * 3.0f;
    const float d = pressed ? 0.06f : 0.0f;
    const D2D1_GRADIENT_STOP fill[] = {
        {0.0f, Rgb(0.95f - d, 0.98f - d, 1.0f - d)},
        {0.5f, Rgb(0.88f - d, 0.94f - d, 0.99f - d)},
        {1.0f, Rgb(0.80f - d, 0.89f - d, 0.98f - d)},
    };
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(Rgb(0.49f, 0.66f, 0.87f), &brush))) {
        return;
    }
    if (const auto gradient = VerticalGradient(context, shape.top, shape.bottom, fill)) {
        FillRounded(context, shape, radius, gradient.Get(), brush.Get(), line);
    }
    brush->SetColor(Rgb(1.0f, 1.0f, 1.0f, 0.75f));
    context->DrawRoundedRectangle(
        D2D1::RoundedRect(Inset(shape, line), radius - line, radius - line), brush.Get(),
        line);
}

}  // namespace

bool JumpMenuText::Prepare(int dpi) noexcept {
    if (format_ && formatDpi_ == dpi) {
        return true;
    }
    if (!factory_ &&
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(factory_.GetAddressOf())))) {
        return false;
    }
    format_.Reset();
    ellipsis_.Reset();
    const float size = kFontSizeDip * static_cast<float>(dpi) / 96.0f;
    if (FAILED(factory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                          DWRITE_FONT_STYLE_NORMAL,
                                          DWRITE_FONT_STRETCH_NORMAL, size, L"fr-fr",
                                          &format_))) {
        return false;
    }
    format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (SUCCEEDED(factory_->CreateEllipsisTrimmingSign(format_.Get(), &ellipsis_))) {
        const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        format_->SetTrimming(&trimming, ellipsis_.Get());
    }
    formatDpi_ = dpi;
    return true;
}

float JumpMenuText::Measure(const std::wstring& text, int dpi) noexcept {
    if (!Prepare(dpi)) {
        return 0.0f;
    }
    ComPtr<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(factory_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()),
                                          format_.Get(), 10000.0f, 1000.0f, &layout)) ||
        FAILED(layout->GetMetrics(&metrics))) {
        return 0.0f;
    }
    return metrics.widthIncludingTrailingWhitespace;
}

void JumpMenuText::Draw(ID2D1DeviceContext* context, const std::wstring& text,
                        const D2D1_RECT_F& box, int dpi) noexcept {
    if (!Prepare(dpi)) {
        return;
    }
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(Rgb(0.08f, 0.08f, 0.10f), &brush))) {
        return;
    }
    context->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), format_.Get(), box,
                       brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void PaintJumpMenu(ID2D1DeviceContext* context, const JumpMenuVisual& visual, float width,
                   float height, JumpMenuText& text) noexcept {
    const float line = LineWidth(visual.dpi);
    D2D1_MATRIX_3X2_F previous;
    context->GetTransform(&previous);
    context->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, visual.offset) * previous);
    const bool fading = visual.opacity < 1.0f;
    if (fading) {
        context->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), nullptr,
                                                  D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                                  D2D1::IdentityMatrix(),
                                                  std::max(visual.opacity, 0.0f)),
                           nullptr);
    }

    PaintJumpFrame(context, visual.dpi, visual.colorization, visual.panel, width, height);

    for (const JumpMenuItemVisual& item : visual.items) {
        if (item.hover) {
            PaintHover(context, ToF(item.bounds), line);
        }
        PaintGlyph(context, item, line);
        text.Draw(context, item.label, ToF(item.text), visual.dpi);
    }

    if (fading) {
        context->PopLayer();
    }
    context->SetTransform(previous);
}

void PaintJumpFrame(ID2D1DeviceContext* context, int dpi, std::uint32_t colorization,
                    const Rect& panelRect, float width, float height) noexcept {
    const float line = LineWidth(dpi);
    // Cadre : le verre des autres panneaux (miniatures).
    FlyoutVisual frame;
    frame.dpi = dpi;
    frame.colorization = colorization;
    GlowText unused;
    PaintFlyout(context, frame, width, height, unused);

    // Panneau clair.
    const D2D1_RECT_F panel = ToF(panelRect);
    const D2D1_GRADIENT_STOP light[] = {
        {0.0f, Rgb(1.0f, 1.0f, 1.0f)},
        {1.0f, Rgb(0.94f, 0.95f, 0.97f)},
    };
    ComPtr<ID2D1SolidColorBrush> border;
    if (SUCCEEDED(context->CreateSolidColorBrush(Rgb(0.36f, 0.44f, 0.55f, 0.9f), &border))) {
        if (const auto fill = VerticalGradient(context, panel.top, panel.bottom, light)) {
            FillRounded(context, Inset(panel, line * 0.5f), line * 3.0f, fill.Get(),
                        border.Get(), line);
        }
    }
}

void PaintJumpHover(ID2D1DeviceContext* context, const Rect& box, int dpi,
                    bool pressed) noexcept {
    PaintHover(context, ToF(box), LineWidth(dpi), pressed);
}

void PaintPanelCellHover(ID2D1DeviceContext* context, const Rect& cellRect, int dpi,
                         bool pressed) noexcept {
    const float line = LineWidth(dpi);
    const D2D1_RECT_F cell = ToF(cellRect);
    const float inset = std::floor((cell.right - cell.left) * 0.12f);
    const D2D1_RECT_F box =
        D2D1::RectF(cell.left + inset, cell.top + inset * 0.5f, cell.right - inset,
                    cell.bottom - inset * 0.5f);
    if (pressed) {
        // Creux : gris plus foncé en haut et sur les bords, plus clair au milieu.
        const D2D1_GRADIENT_STOP sunk[] = {
            {0.0f, Rgb(0.0f, 0.0f, 0.0f, 0.24f)},
            {0.25f, Rgb(0.0f, 0.0f, 0.0f, 0.14f)},
            {0.8f, Rgb(0.0f, 0.0f, 0.0f, 0.11f)},
            {1.0f, Rgb(0.0f, 0.0f, 0.0f, 0.18f)},
        };
        if (const auto fill = VerticalGradient(context, box.top, box.bottom, sunk)) {
            context->FillRectangle(box, fill.Get());
        }
        ComPtr<ID2D1SolidColorBrush> edge;
        if (SUCCEEDED(context->CreateSolidColorBrush(Rgb(0.0f, 0.0f, 0.0f, 0.12f), &edge))) {
            context->FillRectangle(
                D2D1::RectF(box.left, box.top, box.left + 2.0f * line, box.bottom), edge.Get());
            context->FillRectangle(
                D2D1::RectF(box.right - 2.0f * line, box.top, box.right, box.bottom),
                edge.Get());
        }
    }
    // Filets gris des deux côtés, estompés en haut et en bas.
    const float top = box.top + (box.bottom - box.top) * 0.08f;
    const float bottom = box.bottom - (box.bottom - box.top) * 0.08f;
    const D2D1_GRADIENT_STOP gray[] = {
        {0.0f, Rgb(0.45f, 0.48f, 0.52f, 0.0f)},
        {0.2f, Rgb(0.45f, 0.48f, 0.52f, 0.55f)},
        {0.8f, Rgb(0.45f, 0.48f, 0.52f, 0.55f)},
        {1.0f, Rgb(0.45f, 0.48f, 0.52f, 0.0f)},
    };
    const D2D1_GRADIENT_STOP white[] = {
        {0.0f, Rgb(1.0f, 1.0f, 1.0f, 0.0f)},
        {0.2f, Rgb(1.0f, 1.0f, 1.0f, 0.9f)},
        {0.8f, Rgb(1.0f, 1.0f, 1.0f, 0.9f)},
        {1.0f, Rgb(1.0f, 1.0f, 1.0f, 0.0f)},
    };
    const auto grayBrush = VerticalGradient(context, top, bottom, gray);
    const auto whiteBrush = VerticalGradient(context, top, bottom, white);
    if (!grayBrush || !whiteBrush) {
        return;
    }
    for (const float x : {std::floor(box.left), std::floor(box.right) - 2.0f * line}) {
        context->FillRectangle(D2D1::RectF(x, top, x + line, bottom), grayBrush.Get());
        context->FillRectangle(D2D1::RectF(x + line, top, x + 2.0f * line, bottom),
                               whiteBrush.Get());
    }
}

void PaintOverflowStrip(ID2D1DeviceContext* context, const Rect& stripRect,
                        const Rect& panelRect, int dpi) noexcept {
    const float line = LineWidth(dpi);
    const D2D1_RECT_F panel = Inset(ToF(panelRect), line);
    D2D1_RECT_F strip = ToF(stripRect);
    strip.left = panel.left;
    strip.right = panel.right;
    strip.bottom = panel.bottom;
    const D2D1_GRADIENT_STOP fill[] = {
        {0.0f, Rgb(0.93f, 0.95f, 0.98f)},
        {1.0f, Rgb(0.86f, 0.90f, 0.96f)},
    };
    if (const auto gradient = VerticalGradient(context, strip.top, strip.bottom, fill)) {
        // Coins du bas arrondis comme le panneau : rectangle arrondi rogné en haut.
        context->PushAxisAlignedClip(strip, D2D1_ANTIALIAS_MODE_ALIASED);
        FillRounded(context,
                    D2D1::RectF(strip.left, strip.top - line * 6.0f, strip.right,
                                strip.bottom),
                    line * 2.5f, gradient.Get(), nullptr, line);
        context->PopAxisAlignedClip();
    }
    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(context->CreateSolidColorBrush(Rgb(0.78f, 0.83f, 0.90f), &brush))) {
        context->FillRectangle(D2D1::RectF(strip.left, strip.top, strip.right,
                                           strip.top + line),
                               brush.Get());
    }
}

void PaintPanelIcon(ID2D1DeviceContext* context, ID2D1Bitmap* icon, const D2D1_RECT_F& box,
                    int dpi, bool light) noexcept {
    if (!icon) {
        return;
    }
    const auto draw = [&] {
        context->DrawBitmap(icon, box, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
    };
    if (!light) {
        draw();
        return;
    }
    // Silhouette floutée en noir sous l'icône, deux fois pour un contour dense.
    ComPtr<ID2D1CommandList> shape;
    ComPtr<ID2D1Image> previous;
    ComPtr<ID2D1Effect> shadow;
    if (FAILED(context->CreateCommandList(&shape)) ||
        FAILED(context->CreateEffect(CLSID_D2D1Shadow, &shadow))) {
        draw();
        return;
    }
    context->GetTarget(&previous);
    context->SetTarget(shape.Get());
    draw();
    context->SetTarget(previous.Get());
    if (FAILED(shape->Close())) {
        return;
    }
    shadow->SetInput(0, shape.Get());
    shadow->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION,
                     0.9f * static_cast<float>(dpi) / 96.0f);
    shadow->SetValue(D2D1_SHADOW_PROP_COLOR, D2D1::Vector4F(0.0f, 0.0f, 0.0f, 0.9f));
    context->DrawImage(shadow.Get());
    context->DrawImage(shadow.Get());
    context->DrawImage(shape.Get());
}

void PaintNativeBarGlyph(ID2D1DeviceContext* context, const Rect& boxRect,
                         int dpi) noexcept {
    const float line = LineWidth(dpi);
    const D2D1_RECT_F box = ToF(boxRect);
    const Grid g{box, (box.right - box.left) / 16.0f};
    // Barre miniature : bande sombre bleutée, reflet en haut, trois icônes.
    const D2D1_RECT_F bar = g.R(0.5f, 9.5f, 15.5f, 15.0f);
    const D2D1_GRADIENT_STOP glass[] = {
        {0.0f, Rgb(0.45f, 0.60f, 0.78f)},
        {0.45f, Rgb(0.20f, 0.33f, 0.52f)},
        {1.0f, Rgb(0.12f, 0.22f, 0.38f)},
    };
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(Rgb(0.08f, 0.14f, 0.26f), &brush))) {
        return;
    }
    if (const auto fill = VerticalGradient(context, bar.top, bar.bottom, glass)) {
        FillRounded(context, bar, g.unit * 1.0f, fill.Get(), brush.Get(), line);
    }
    const D2D1_COLOR_F tiles[] = {Rgb(0.95f, 0.75f, 0.25f), Rgb(0.45f, 0.80f, 0.95f),
                                  Rgb(0.95f, 0.95f, 0.97f)};
    for (int i = 0; i < 3; ++i) {
        brush->SetColor(tiles[i]);
        const float x = 3.0f + static_cast<float>(i) * 3.4f;
        context->FillRectangle(g.R(x, 11.2f, x + 2.2f, 13.4f), brush.Get());
    }
    // Flèche vers le haut, au-dessus de la barre.
    brush->SetColor(Rgb(0.18f, 0.42f, 0.78f));
    const float stroke = std::max(line * 1.3f, g.unit * 1.6f);
    context->DrawLine(g.P(8.0f, 7.6f), g.P(8.0f, 1.8f), brush.Get(), stroke);
    context->DrawLine(g.P(8.0f, 1.4f), g.P(5.0f, 4.6f), brush.Get(), stroke);
    context->DrawLine(g.P(8.0f, 1.4f), g.P(11.0f, 4.6f), brush.Get(), stroke);
}

}  // namespace seventaskbar
