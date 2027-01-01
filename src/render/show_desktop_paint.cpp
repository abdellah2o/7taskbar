#include "render/show_desktop_paint.h"

#include <wrl/client.h>

#include <array>
#include <cstddef>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

// Relevé pixel par pixel devant des fonds unis, au repos, survolé et enfoncé
// (docs/calibrage-win7.md) : un bouton de 15 sur 40 fait de couches noires ou blanches,
// dont voici l'opacité le long d'une ligne ou d'une colonne.
struct Level {
    float at;  // rang du pixel, de 0 à 39 (ou 14)
    float opacity;
};
constexpr float kColumns = 15.0f;
constexpr float kRows = 40.0f;

// Cadre noir, le même dans les trois états.
constexpr std::array<Level, 11> kFrameLeft{{{1, 0.30f}, {4, 0.33f}, {8, 0.38f}, {12, 0.43f},
                                            {15, 0.45f}, {18, 0.45f}, {22, 0.43f}, {26, 0.42f},
                                            {30, 0.39f}, {34, 0.36f}, {38, 0.33f}}};
constexpr std::array<Level, 11> kFrameRight{{{1, 0.37f}, {4, 0.40f}, {6, 0.43f}, {10, 0.45f},
                                             {12, 0.45f}, {18, 0.43f}, {22, 0.40f}, {26, 0.38f},
                                             {30, 0.35f}, {34, 0.32f}, {38, 0.31f}}};
constexpr std::array<Level, 5> kFrameTop{
    {{0, 0.30f}, {5, 0.31f}, {9, 0.32f}, {13, 0.35f}, {14, 0.30f}}};
constexpr std::array<Level, 4> kFrameBottom{{{0, 0.32f}, {5, 0.31f}, {13, 0.30f}, {14, 0.32f}}};
// Voile à l'intérieur : noir au repos, blanc sinon.
constexpr std::array<Level, 11> kVeilRest{{{1, 0.35f}, {4, 0.35f}, {8, 0.33f}, {12, 0.32f},
                                           {18, 0.29f}, {22, 0.28f}, {26, 0.25f}, {30, 0.17f},
                                           {34, 0.08f}, {36, 0.04f}, {38, 0.01f}}};
constexpr std::array<Level, 9> kVeilHover{{{1, 0.32f}, {4, 0.28f}, {8, 0.24f}, {12, 0.19f},
                                           {16, 0.15f}, {20, 0.11f}, {24, 0.09f}, {30, 0.08f},
                                           {38, 0.07f}}};
constexpr std::array<Level, 8> kVeilPressed{{{1, 0.67f}, {4, 0.66f}, {8, 0.62f}, {12, 0.58f},
                                             {16, 0.55f}, {20, 0.53f}, {26, 0.51f}, {38, 0.50f}}};
// Liseré blanc.
constexpr std::array<Level, 12> kRimLeft{{{1, 0.60f}, {4, 0.60f}, {6, 0.58f}, {10, 0.48f},
                                          {14, 0.36f}, {18, 0.23f}, {22, 0.14f}, {25, 0.12f},
                                          {28, 0.12f}, {30, 0.14f}, {34, 0.21f}, {38, 0.29f}}};
constexpr std::array<Level, 12> kRimRight{{{1, 0.50f}, {4, 0.42f}, {8, 0.29f}, {12, 0.18f},
                                           {15, 0.125f}, {20, 0.12f}, {22, 0.15f}, {26, 0.21f},
                                           {30, 0.29f}, {33, 0.34f}, {36, 0.36f}, {38, 0.36f}}};
constexpr std::array<Level, 5> kRimTop{
    {{1, 0.60f}, {6, 0.60f}, {9, 0.57f}, {11, 0.53f}, {13, 0.50f}}};
constexpr std::array<Level, 5> kRimBottom{
    {{1, 0.29f}, {4, 0.32f}, {6, 0.35f}, {8, 0.36f}, {13, 0.36f}}};
// Reflet en biais : opacité selon la distance au coin du haut, à gauche ; une colonne y
// compte pour `kSheenSlant` ligne.
constexpr std::array<Level, 10> kSheen{{{0, 0.39f}, {2, 0.31f}, {4, 0.24f}, {6, 0.17f},
                                        {7, 0.14f}, {8, 0.11f}, {9, 0.08f}, {10, 0.06f},
                                        {12, 0.01f}, {13, 0.0f}}};
constexpr float kSheenSlant = 0.373f;

// Dégradé noir (`tone` 0) ou blanc (1) entre deux points ; `first` et `count` : rangs
// correspondant à ces points.
template <std::size_t N>
ComPtr<ID2D1LinearGradientBrush> Fade(ID2D1DeviceContext* context, D2D1_POINT_2F from,
                                      D2D1_POINT_2F to, const std::array<Level, N>& levels,
                                      float tone, float first, float count) noexcept {
    std::array<D2D1_GRADIENT_STOP, N> stops{};
    for (std::size_t i = 0; i < N; ++i) {
        stops[i] = {(levels[i].at - first) / count,
                    D2D1::ColorF(tone, tone, tone, levels[i].opacity)};
    }
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> brush;
    if (SUCCEEDED(context->CreateGradientStopCollection(stops.data(), static_cast<UINT32>(N),
                                                        &collection))) {
        context->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(from, to),
                                           collection.Get(), &brush);
    }
    return brush;
}

// Le reflet, dans le repère du bouton (15 sur 40), coupé par une courbe.
void PaintSheen(ID2D1DeviceContext* context, const D2D1_RECT_F& box) noexcept {
    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1PathGeometry> shape;
    ComPtr<ID2D1GeometrySink> sink;
    context->GetFactory(&factory);
    if (FAILED(factory->CreatePathGeometry(&shape)) || FAILED(shape->Open(&sink))) {
        return;
    }
    sink->BeginFigure({0.0f, 0.0f}, D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine({kColumns, 0.0f});
    sink->AddLine({kColumns, 7.25f});
    sink->AddLine({13.0f, 7.25f});
    sink->AddQuadraticBezier({{4.0f, 7.25f}, {2.0f, 17.0f}});
    sink->AddLine({0.0f, 17.0f});
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    // Depuis le milieu du pixel (2, 2), perpendiculairement aux lignes d'égale opacité.
    const float reach = kSheen.back().at / (1.0f + kSheenSlant * kSheenSlant);
    const auto brush = Fade(context, {2.5f, 2.5f}, {2.5f + kSheenSlant * reach, 2.5f + reach},
                            kSheen, 1.0f, 0.0f, kSheen.back().at);
    if (FAILED(sink->Close()) || !brush) {
        return;
    }
    D2D1_MATRIX_3X2_F before;
    context->GetTransform(&before);
    context->SetTransform(D2D1::Matrix3x2F::Scale((box.right - box.left) / kColumns,
                                                  (box.bottom - box.top) / kRows) *
                          D2D1::Matrix3x2F::Translation(box.left, box.top) *
                          *D2D1::Matrix3x2F::ReinterpretBaseType(&before));
    context->FillGeometry(shape.Get(), brush.Get());
    context->SetTransform(before);
}

}  // namespace

void PaintShowDesktop(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                      bool hover, bool pressed) noexcept {
    // Les rangs sont ceux du milieu des pixels : une demi-unité de décalage.
    const auto down = [&](const auto& levels, float tone, const D2D1_RECT_F& area) {
        if (const auto brush = Fade(context, {0.0f, box.top}, {0.0f, box.bottom}, levels, tone,
                                    -0.5f, kRows)) {
            context->FillRectangle(area, brush.Get());
        }
    };
    const auto across = [&](const auto& levels, float tone, const D2D1_RECT_F& area) {
        if (const auto brush = Fade(context, {box.left, 0.0f}, {box.right, 0.0f}, levels, tone,
                                    -0.5f, kColumns)) {
            context->FillRectangle(area, brush.Get());
        }
    };
    const auto inset = [&box](float by) {
        return D2D1_RECT_F{box.left + by, box.top + by, box.right - by, box.bottom - by};
    };
    const D2D1_RECT_F rim = inset(line);
    const D2D1_RECT_F inner = inset(2.0f * line);

    across(kFrameTop, 0.0f, {box.left, box.top, box.right, rim.top});
    across(kFrameBottom, 0.0f, {box.left, rim.bottom, box.right, box.bottom});
    down(kFrameLeft, 0.0f, {box.left, rim.top, rim.left, rim.bottom});
    down(kFrameRight, 0.0f, {rim.right, rim.top, box.right, rim.bottom});

    if (pressed) {
        down(kVeilPressed, 1.0f, rim);
    } else if (hover) {
        down(kVeilHover, 1.0f, rim);
    } else {
        down(kVeilRest, 0.0f, rim);
    }
    context->PushAxisAlignedClip(inner, D2D1_ANTIALIAS_MODE_ALIASED);
    PaintSheen(context, box);
    context->PopAxisAlignedClip();

    down(kRimLeft, 1.0f, {rim.left, rim.top, inner.left, rim.bottom});
    down(kRimRight, 1.0f, {inner.right, rim.top, rim.right, rim.bottom});
    across(kRimTop, 1.0f, {inner.left, rim.top, inner.right, inner.top});
    across(kRimBottom, 1.0f, {inner.left, inner.bottom, inner.right, rim.bottom});
}

}  // namespace seventaskbar
