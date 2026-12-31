#include "render/window_frame.h"

#include <algorithm>
#include <iterator>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

D2D1_COLOR_F Black(float alpha) noexcept { return D2D1::ColorF(0.0f, 0.0f, 0.0f, alpha); }

D2D1_RECT_F Inset(const D2D1_RECT_F& r, float by) noexcept {
    return D2D1::RectF(r.left + by, r.top + by, r.right - by, r.bottom - by);
}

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

}  // namespace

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

void PaintWindowShadow(ID2D1DeviceContext* context, const D2D1_RECT_F& r, bool active,
                       float line) noexcept {
    ComPtr<ID2D1Factory> factory;
    context->GetFactory(&factory);
    ComPtr<ID2D1SolidColorBrush> brush;
    if (!factory || FAILED(context->CreateSolidColorBrush(Black(0.0f), &brush))) {
        return;
    }
    const ComPtr<ID2D1PathGeometry> window = FrameGeometry(factory.Get(), r, kOuterShape, line);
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
            (active ? 9.0f + 0.9f * reach
                          : 8.0f + 0.5f * reach + 0.04f * reach * reach) *
            line;
        brush->SetColor(Black(step.alpha));
        context->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(r.left - step.left * line, r.top - step.top * line,
                            r.right + step.right * line, r.bottom + step.bottom * line),
                round, round),
            brush.Get());
    };
    if (active) {
        std::for_each(std::begin(kActiveShadow), std::end(kActiveShadow), paint);
    } else {
        std::for_each(std::begin(kInactiveShadow), std::end(kInactiveShadow), paint);
    }
    context->PopLayer();
}

}  // namespace seventaskbar
