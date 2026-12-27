#include "render/peek_paint.h"

#include <algorithm>
#include <cstddef>
#include <iterator>

#include "render/gradients.h"

using Microsoft::WRL::ComPtr;

// Verre de l'Aero Peek de Windows 7, redessiné par code d'après des mesures :
// différence entre l'aperçu et le bureau seul dans une machine virtuelle, en
// 1280x960 et en 1920x1080 (méthode et valeurs : docs/m5.md). Aucune image de
// Windows n'est reprise.
namespace seventaskbar {
namespace {

D2D1_COLOR_F White(float alpha) noexcept { return D2D1::ColorF(1.0f, 1.0f, 1.0f, alpha); }
D2D1_COLOR_F Black(float alpha) noexcept { return D2D1::ColorF(0.0f, 0.0f, 0.0f, alpha); }

D2D1_RECT_F Inset(const D2D1_RECT_F& r, float by) noexcept {
    return D2D1::RectF(r.left + by, r.top + by, r.right - by, r.bottom - by);
}

// Stries : un profil le long d'un seul axe oblique, étiré à la taille de l'écran.
// Position de 0 à 1, opacité, lumière ajoutée (de 0, noir, à l'opacité, blanc).
struct Streak {
    float position;
    float alpha;
    float light;
};
constexpr Streak kStreaks[] = {
    {0.0007f, 0.046f, 0.001f}, {0.0350f, 0.043f, 0.000f}, {0.0693f, 0.020f, 0.016f},
    {0.1007f, 0.000f, 0.000f}, {0.1207f, 0.000f, 0.000f}, {0.1750f, 0.024f, 0.001f},
    {0.1921f, 0.032f, 0.032f}, {0.2450f, 0.055f, 0.001f}, {0.2550f, 0.062f, 0.061f},
    {0.2907f, 0.086f, 0.086f}, {0.3093f, 0.079f, 0.078f}, {0.3307f, 0.052f, 0.024f},
    {0.3507f, 0.036f, 0.000f}, {0.3564f, 0.043f, 0.002f}, {0.3679f, 0.061f, 0.060f},
    {0.3836f, 0.086f, 0.086f}, {0.3879f, 0.074f, 0.074f}, {0.3921f, 0.021f, 0.021f},
    {0.3964f, 0.000f, 0.000f}, {0.4179f, 0.021f, 0.020f}, {0.4264f, 0.032f, 0.000f},
    {0.4550f, 0.070f, 0.001f}, {0.4579f, 0.073f, 0.015f}, {0.4636f, 0.078f, 0.073f},
    {0.4693f, 0.079f, 0.079f}, {0.4964f, 0.068f, 0.066f}, {0.5036f, 0.060f, 0.009f},
    {0.5064f, 0.059f, 0.000f}, {0.5536f, 0.025f, 0.000f}, {0.5893f, 0.032f, 0.000f},
    {0.5993f, 0.042f, 0.042f}, {0.6421f, 0.086f, 0.086f}, {0.6650f, 0.083f, 0.081f},
    {0.6979f, 0.080f, 0.001f}, {0.7007f, 0.079f, 0.009f}, {0.7050f, 0.079f, 0.056f},
    {0.7079f, 0.079f, 0.074f}, {0.7136f, 0.078f, 0.069f}, {0.7321f, 0.079f, 0.011f},
    {0.7379f, 0.080f, 0.004f}, {0.7407f, 0.080f, 0.017f}, {0.7450f, 0.080f, 0.065f},
    {0.7479f, 0.080f, 0.078f}, {0.7650f, 0.079f, 0.079f}, {0.7907f, 0.066f, 0.065f},
    {0.8050f, 0.045f, 0.001f}, {0.8307f, 0.005f, 0.000f}, {0.8407f, 0.000f, 0.000f},
    {0.8521f, 0.006f, 0.000f}, {0.8607f, 0.023f, 0.000f}, {0.8693f, 0.042f, 0.025f},
    {0.8764f, 0.042f, 0.041f}, {0.8879f, 0.038f, 0.000f}, {0.9107f, 0.032f, 0.032f},
    {0.9521f, 0.008f, 0.005f}, {0.9993f, 0.000f, 0.000f},
};
// L'axe : t = (x/largeur + kStreakSlope * (1 - y/hauteur)) / (1 + kStreakSlope).
constexpr float kStreakSlope = 0.4157f;

// Ombre : rectangles arrondis empilés, du plus petit au plus grand. Débords en
// filets de chaque côté ; elle porte vers le bas et la droite.
struct ShadowStep {
    float alpha;
    float left;
    float top;
    float right;
    float bottom;
};
constexpr ShadowStep kActiveShadow[] = {
    {0.1746f, 0.2f, 0.0f, 1.0f, 1.4f},
    {0.1195f, 0.4f, 0.0f, 2.0f, 2.5f},
    {0.0961f, 0.5f, 0.6f, 3.0f, 3.7f},
    {0.0687f, 1.2f, 0.9f, 4.0f, 5.0f},
    {0.0685f, 2.0f, 1.5f, 5.0f, 6.0f},
    {0.0667f, 2.3f, 1.7f, 6.0f, 7.0f},
    {0.0613f, 2.9f, 2.2f, 7.0f, 8.1f},
    {0.0507f, 3.9f, 3.2f, 8.0f, 9.0f},
    {0.0415f, 4.9f, 3.4f, 9.0f, 10.0f},
    {0.0399f, 5.9f, 4.7f, 10.0f, 10.9f},
    {0.0309f, 6.9f, 5.7f, 11.0f, 12.0f},
    {0.0279f, 7.9f, 6.8f, 12.0f, 13.0f},
    {0.0231f, 8.8f, 7.8f, 13.0f, 14.1f},
    {0.0165f, 10.1f, 9.0f, 14.0f, 15.1f},
    {0.0142f, 11.0f, 9.7f, 15.0f, 15.7f},
    {0.0071f, 12.0f, 10.7f, 16.0f, 17.0f},
    {0.0090f, 12.9f, 11.7f, 17.0f, 18.5f},
};
constexpr ShadowStep kInactiveShadow[] = {
    {0.0843f, 0.0f, 0.1f, 1.0f, 1.0f},
    {0.0666f, 0.9f, 0.7f, 2.0f, 2.0f},
    {0.0495f, 1.2f, 1.6f, 3.0f, 3.0f},
    {0.0419f, 2.2f, 1.6f, 4.0f, 3.9f},
    {0.0361f, 2.7f, 2.9f, 5.0f, 5.0f},
    {0.0259f, 4.1f, 4.1f, 6.0f, 6.1f},
    {0.0193f, 5.1f, 5.1f, 7.0f, 7.1f},
    {0.0101f, 5.9f, 5.9f, 8.0f, 7.9f},
    {0.0050f, 6.8f, 6.8f, 9.0f, 8.9f},
};

// Coins hauts : voile blanc hors d'un grand cercle, de taille fixe quelle que soit
// la fenêtre. Centre depuis le coin de la fenêtre, rayon du dégradé.
constexpr float kCornerCenterX = 346.8f;
constexpr float kCornerCenterY = 400.7f;
constexpr float kCornerReach = 532.0f;
constexpr D2D1_GRADIENT_STOP CornerStop(float radius, float alpha) noexcept {
    return {radius / kCornerReach, {1.0f, 1.0f, 1.0f, alpha}};
}
constexpr D2D1_GRADIENT_STOP kCorner[] = {
    CornerStop(0.0f, 0.0f),     CornerStop(410.0f, 0.0f),   CornerStop(420.0f, 0.012f),
    CornerStop(428.0f, 0.040f), CornerStop(436.0f, 0.094f), CornerStop(444.0f, 0.166f),
    CornerStop(452.0f, 0.235f), CornerStop(460.0f, 0.283f), CornerStop(468.0f, 0.316f),
    CornerStop(480.0f, 0.341f), CornerStop(500.0f, 0.364f), CornerStop(532.0f, 0.384f),
};

// Coins de la fenêtre : presque un pan coupé, relevé au pixel. En filets : retrait
// du bord, début de la courbe et point de contrôle, depuis le coin.
struct FrameShape {
    float inset;
    float end;
    float control;
};
constexpr FrameShape kOuterShape{0.0f, 5.0f, 1.2f};
constexpr FrameShape kInnerShape{1.0f, 6.0f, 2.2f};
constexpr FrameShape kBlackLine{0.5f, 5.6f, 1.7f};
constexpr FrameShape kWhiteLine{1.5f, 6.5f, 2.8f};

ComPtr<ID2D1PathGeometry> FrameGeometry(ID2D1Factory* factory, const D2D1_RECT_F& rect,
                                        const FrameShape& shape, float line) noexcept {
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) {
        return nullptr;
    }
    const D2D1_RECT_F r = Inset(rect, shape.inset * line);
    const float room = std::max(0.0f, std::min(rect.right - rect.left,
                                               rect.bottom - rect.top) * 0.5f);
    const float e = std::min(shape.end * line, room);
    const float c = std::min(shape.control * line, room);
    const auto corner = [&](float cx, float cy, float x, float y) {
        sink->AddQuadraticBezier(
            D2D1::QuadraticBezierSegment(D2D1::Point2F(cx, cy), D2D1::Point2F(x, y)));
    };
    sink->BeginFigure(D2D1::Point2F(rect.left + e, r.top), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(D2D1::Point2F(rect.right - e, r.top));
    corner(rect.right - c, rect.top + c, r.right, rect.top + e);
    sink->AddLine(D2D1::Point2F(r.right, rect.bottom - e));
    corner(rect.right - c, rect.bottom - c, rect.right - e, r.bottom);
    sink->AddLine(D2D1::Point2F(rect.left + e, r.bottom));
    corner(rect.left + c, rect.bottom - c, r.left, rect.bottom - e);
    sink->AddLine(D2D1::Point2F(r.left, rect.top + e));
    corner(rect.left + c, rect.top + c, rect.left + e, r.top);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    return SUCCEEDED(sink->Close()) ? path : nullptr;
}

ComPtr<ID2D1LinearGradientBrush> StreakBrush(ID2D1DeviceContext* context,
                                             const D2D1_RECT_F& screen) noexcept {
    ComPtr<ID2D1LinearGradientBrush> brush;
    const float width = screen.right - screen.left;
    const float height = screen.bottom - screen.top;
    if (width <= 0.0f || height <= 0.0f) {
        return brush;
    }
    D2D1_GRADIENT_STOP stops[std::size(kStreaks)];
    for (std::size_t i = 0; i < std::size(kStreaks); ++i) {
        const Streak& s = kStreaks[i];
        const float gray = s.alpha > 0.0f ? std::min(1.0f, s.light / s.alpha) : 0.0f;
        stops[i] = {s.position, D2D1::ColorF(gray, gray, gray, s.alpha)};
    }
    ComPtr<ID2D1GradientStopCollection1> collection;
    if (FAILED(context->CreateGradientStopCollection(
            stops, static_cast<UINT32>(std::size(stops)), D2D1_COLOR_SPACE_SRGB,
            D2D1_COLOR_SPACE_SRGB, D2D1_BUFFER_PRECISION_16BPC_FLOAT, D2D1_EXTEND_MODE_CLAMP,
            D2D1_COLOR_INTERPOLATION_MODE_PREMULTIPLIED, &collection))) {
        return brush;
    }
    // Points où l'axe vaut 0 et 1, sur la perpendiculaire aux stries.
    const float gx = 1.0f / ((1.0f + kStreakSlope) * width);
    const float gy = -kStreakSlope / ((1.0f + kStreakSlope) * height);
    const float at0 = kStreakSlope / (1.0f + kStreakSlope);
    const float norm = gx * gx + gy * gy;
    const D2D1_POINT_2F start =
        D2D1::Point2F(screen.left - at0 * gx / norm, screen.top - at0 * gy / norm);
    context->CreateLinearGradientBrush(
        D2D1::LinearGradientBrushProperties(
            start, D2D1::Point2F(start.x + gx / norm, start.y + gy / norm)),
        collection.Get(), &brush);
    return brush;
}

// Les stries couvrent la réunion des fenêtres, une seule fois : elles ne se
// cumulent pas là où des plaques se recouvrent.
void PaintStreaks(ID2D1DeviceContext* context, ID2D1Factory* factory,
                  const std::vector<PeekSheet>& sheets, float line,
                  const D2D1_RECT_F& screen) {
    std::vector<ComPtr<ID2D1Geometry>> shapes;
    std::vector<ID2D1Geometry*> raw;
    for (const PeekSheet& sheet : sheets) {
        ComPtr<ID2D1Geometry> shape;
        if (sheet.maximized) {
            ComPtr<ID2D1RectangleGeometry> whole;
            factory->CreateRectangleGeometry(sheet.rect, &whole);
            shape = whole;
        } else {
            shape = FrameGeometry(factory, sheet.rect, kInnerShape, line);
        }
        if (shape) {
            raw.push_back(shape.Get());
            shapes.push_back(std::move(shape));
        }
    }
    ComPtr<ID2D1GeometryGroup> all;
    const auto brush = StreakBrush(context, screen);
    if (brush && !raw.empty() &&
        SUCCEEDED(factory->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, raw.data(),
                                               static_cast<UINT32>(raw.size()), &all))) {
        context->FillGeometry(all.Get(), brush.Get());
    }
}

// Ombre portée, seulement hors de la fenêtre.
void PaintShadow(ID2D1DeviceContext* context, ID2D1Factory* factory,
                 ID2D1SolidColorBrush* brush, const PeekSheet& sheet, float line) noexcept {
    const D2D1_RECT_F& r = sheet.rect;
    const ComPtr<ID2D1PathGeometry> window = FrameGeometry(factory, r, kOuterShape, line);
    ComPtr<ID2D1RectangleGeometry> extent;
    ComPtr<ID2D1PathGeometry> outside;
    ComPtr<ID2D1GeometrySink> sink;
    ComPtr<ID2D1Layer> layer;
    if (!window ||
        FAILED(factory->CreateRectangleGeometry(Inset(r, -20.0f * line), &extent)) ||
        FAILED(factory->CreatePathGeometry(&outside)) || FAILED(outside->Open(&sink)) ||
        FAILED(extent->CombineWithGeometry(window.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr,
                                           sink.Get())) ||
        FAILED(sink->Close()) || FAILED(context->CreateLayer(&layer))) {
        return;
    }
    context->PushLayer(D2D1::LayerParameters(Inset(r, -20.0f * line), outside.Get()),
                       layer.Get());
    const auto paint = [&](const ShadowStep& step) {
        // Arrondi relevé sur les diagonales : il s'ouvre avec la distance.
        const float reach = step.right;
        const float round =
            (sheet.active ? 9.0f + 0.9f * reach
                          : 8.0f + 0.5f * reach + 0.04f * reach * reach) *
            line;
        brush->SetColor(Black(step.alpha));
        context->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(r.left - step.left * line, r.top - step.top * line,
                            r.right + step.right * line, r.bottom + step.bottom * line),
                round, round),
            brush);
    };
    if (sheet.active) {
        std::for_each(std::begin(kActiveShadow), std::end(kActiveShadow), paint);
    } else {
        std::for_each(std::begin(kInactiveShadow), std::end(kInactiveShadow), paint);
    }
    context->PopLayer();
}

void PaintCorners(ID2D1DeviceContext* context, ID2D1Factory* factory, const PeekSheet& sheet,
                  float line) noexcept {
    const D2D1_RECT_F r = Inset(sheet.rect, line);
    const float middle = (r.left + r.right) * 0.5f;
    const float reach = kCornerReach * line;
    const float centerY = sheet.rect.top + kCornerCenterY * line;
    const float bottom = std::min(r.bottom, centerY);
    const float centers[] = {sheet.rect.left + kCornerCenterX * line,
                             sheet.rect.right - kCornerCenterX * line};
    // Pas au-delà du centre du cercle : le voile y remonterait au milieu des
    // fenêtres larges.
    const D2D1_RECT_F halves[] = {
        D2D1::RectF(r.left, r.top, std::min(middle, centers[0]), bottom),
        D2D1::RectF(std::max(middle, centers[1]), r.top, r.right, bottom)};
    const ComPtr<ID2D1PathGeometry> shape =
        FrameGeometry(factory, sheet.rect, kInnerShape, line);
    if (!shape) {
        return;
    }
    for (int side = 0; side < 2; ++side) {
        const auto glow = RadialGradient(context, D2D1::Point2F(centers[side], centerY), reach,
                                         reach, kCorner);
        if (!glow) {
            continue;
        }
        glow->SetOpacity(sheet.active ? 1.0f : 0.5f);
        // La plaque arrondie, limitée à sa moitié.
        context->PushAxisAlignedClip(halves[side], D2D1_ANTIALIAS_MODE_ALIASED);
        context->FillGeometry(shape.Get(), glow.Get());
        context->PopAxisAlignedClip();
    }
}

}  // namespace

void PaintPeekGlass(ID2D1DeviceContext* context, const std::vector<PeekSheet>& sheets,
                    float line, const D2D1_RECT_F& screen) noexcept {
    ComPtr<ID2D1Factory> factory;
    context->GetFactory(&factory);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (!factory || FAILED(context->CreateSolidColorBrush(Black(0.0f), &brush))) {
        return;
    }
    try {
        PaintStreaks(context, factory.Get(), sheets, line, screen);
    } catch (...) {
    }
    for (const PeekSheet& sheet : sheets) {
        if (sheet.maximized) {
            continue;
        }
        PaintShadow(context, factory.Get(), brush.Get(), sheet, line);
        PaintCorners(context, factory.Get(), sheet, line);
        // Filet noir à l'extérieur, filet blanc à l'intérieur.
        const float edge = sheet.active ? 0.8f : 0.6f;
        brush->SetColor(Black(edge));
        if (const auto black = FrameGeometry(factory.Get(), sheet.rect, kBlackLine, line)) {
            context->DrawGeometry(black.Get(), brush.Get(), line);
        }
        brush->SetColor(White(edge));
        if (const auto white = FrameGeometry(factory.Get(), sheet.rect, kWhiteLine, line)) {
            context->DrawGeometry(white.Get(), brush.Get(), line);
        }
    }
}

}  // namespace seventaskbar
