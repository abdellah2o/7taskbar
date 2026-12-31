#include "render/app_icon.h"

#include <d2d1_1.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <numbers>
#include <vector>

#include "render/gradients.h"
#include "render/orb.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

// Carreau de verre bleu, comme le bouton « Masquer », et une flèche blanche vers le bas
// posée sur un trait : la barre qui descend.
void DrawHideNative(ID2D1DeviceContext* context, ID2D1Factory* factory, float s) noexcept {
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(D2D1::ColorF(0x081C38), &brush))) {
        return;
    }
    const D2D1_ROUNDED_RECT tile = D2D1::RoundedRect(
        D2D1::RectF(s * 0.05f, s * 0.05f, s * 0.95f, s * 0.95f), s * 0.14f, s * 0.14f);
    const D2D1_GRADIENT_STOP glass[] = {{0.0f, D2D1::ColorF(0x96BEE2)},
                                        {0.5f, D2D1::ColorF(0x4A80B8)},
                                        {0.5f, D2D1::ColorF(0x185496)},
                                        {1.0f, D2D1::ColorF(0x4096D6)}};
    if (const auto fill = VerticalGradient(context, s * 0.05f, s * 0.95f, glass)) {
        context->FillRoundedRectangle(tile, fill.Get());
    }
    context->DrawRoundedRectangle(tile, brush.Get(), std::max(1.0f, s * 0.045f));
    ComPtr<ID2D1PathGeometry> arrow;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreatePathGeometry(&arrow)) || FAILED(arrow->Open(&sink))) {
        return;
    }
    const D2D1_POINT_2F points[] = {
        {s * 0.41f, s * 0.20f}, {s * 0.59f, s * 0.20f}, {s * 0.59f, s * 0.40f},
        {s * 0.76f, s * 0.40f}, {s * 0.50f, s * 0.66f}, {s * 0.24f, s * 0.40f},
        {s * 0.41f, s * 0.40f}};
    sink->BeginFigure(points[0], D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLines(points + 1, static_cast<UINT32>(std::size(points) - 1));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (FAILED(sink->Close())) {
        return;
    }
    brush->SetColor(D2D1::ColorF(D2D1::ColorF::White));
    context->FillGeometry(arrow.Get(), brush.Get());
    context->FillRectangle(D2D1::RectF(s * 0.22f, s * 0.73f, s * 0.78f, s * 0.81f), brush.Get());
}

// Engrenage : corps rond, huit dents, trou au centre ; gris métallique.
void DrawGear(ID2D1DeviceContext* context, ID2D1Factory* factory, D2D1_POINT_2F c,
              float radius) noexcept {
    constexpr int kTeeth = 8;
    std::vector<ComPtr<ID2D1Geometry>> parts;
    ComPtr<ID2D1EllipseGeometry> body;
    if (FAILED(factory->CreateEllipseGeometry(D2D1::Ellipse(c, radius * 0.74f, radius * 0.74f),
                                              &body))) {
        return;
    }
    parts.push_back(body);
    const float half = radius * 0.17f;  // demi-largeur d'une dent
    for (int i = 0; i < kTeeth; ++i) {
        const float angle = static_cast<float>(i) * 360.0f / kTeeth;
        ComPtr<ID2D1RectangleGeometry> tooth;
        ComPtr<ID2D1TransformedGeometry> turned;
        if (SUCCEEDED(factory->CreateRectangleGeometry(
                D2D1::RectF(c.x - half, c.y - radius, c.x + half, c.y), &tooth)) &&
            SUCCEEDED(factory->CreateTransformedGeometry(
                tooth.Get(), D2D1::Matrix3x2F::Rotation(angle, c), &turned))) {
            parts.push_back(turned);
        }
    }
    std::vector<ID2D1Geometry*> raw;
    for (const auto& part : parts) {
        raw.push_back(part.Get());
    }
    ComPtr<ID2D1GeometryGroup> group;
    ComPtr<ID2D1EllipseGeometry> hole;
    ComPtr<ID2D1PathGeometry> gear;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, raw.data(),
                                            static_cast<UINT32>(raw.size()), &group)) ||
        FAILED(factory->CreateEllipseGeometry(D2D1::Ellipse(c, radius * 0.3f, radius * 0.3f),
                                              &hole)) ||
        FAILED(factory->CreatePathGeometry(&gear)) || FAILED(gear->Open(&sink)) ||
        FAILED(group->CombineWithGeometry(hole.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr,
                                          sink.Get())) ||
        FAILED(sink->Close())) {
        return;
    }
    const D2D1_GRADIENT_STOP metal[] = {
        {0.0f, D2D1::ColorF(0.93f, 0.94f, 0.96f)},
        {0.55f, D2D1::ColorF(0.66f, 0.69f, 0.74f)},
        {1.0f, D2D1::ColorF(0.42f, 0.45f, 0.50f)},
    };
    ComPtr<ID2D1GradientStopCollection> stops;
    ComPtr<ID2D1LinearGradientBrush> fill;
    ComPtr<ID2D1SolidColorBrush> outline;
    if (SUCCEEDED(context->CreateGradientStopCollection(metal, 3, &stops)) &&
        SUCCEEDED(context->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(c.x, c.y - radius),
                                                D2D1::Point2F(c.x, c.y + radius)),
            stops.Get(), &fill))) {
        context->FillGeometry(gear.Get(), fill.Get());
    }
    if (SUCCEEDED(context->CreateSolidColorBrush(D2D1::ColorF(0.12f, 0.14f, 0.18f, 0.85f),
                                                 &outline))) {
        context->DrawGeometry(gear.Get(), outline.Get(), std::max(1.0f, radius * 0.1f));
    }
}

}  // namespace

std::vector<std::uint8_t> RenderAppIcon(int size, AppIconKind kind) noexcept {
    if (size <= 0 || size > 256) {
        return {};
    }
    ComPtr<ID2D1Factory1> factory;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> target;
    ComPtr<ID2D1DeviceContext> context;
    const UINT side = static_cast<UINT>(size);
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf())) ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateBitmap(side, side, GUID_WICPixelFormat32bppPBGRA,
                                 WICBitmapCacheOnLoad, &bitmap)) ||
        FAILED(factory->CreateWicBitmapRenderTarget(
            bitmap.Get(),
            D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
            &target)) ||
        FAILED(target.As(&context))) {
        return {};
    }
    const float s = static_cast<float>(size);
    context->BeginDraw();
    context->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    if (kind == AppIconKind::Orb) {
        DrawOrb(context.Get(), D2D1::Point2F(s * 0.5f, s * 0.5f), s * 0.47f, OrbState::Normal);
    } else if (kind == AppIconKind::HideNative) {
        DrawHideNative(context.Get(), factory.Get(), s);
    } else {
        DrawOrb(context.Get(), D2D1::Point2F(s * 0.44f, s * 0.44f), s * 0.42f,
                OrbState::Normal);
        DrawGear(context.Get(), factory.Get(), D2D1::Point2F(s * 0.74f, s * 0.74f), s * 0.25f);
    }
    if (FAILED(context->EndDraw())) {
        return {};
    }

    try {
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(side) * side * 4);
        if (FAILED(bitmap->CopyPixels(nullptr, side * 4, static_cast<UINT>(pixels.size()),
                                      pixels.data()))) {
            return {};
        }
        // Les icônes attendent un alpha non prémultiplié.
        for (std::size_t i = 0; i < pixels.size(); i += 4) {
            const unsigned alpha = pixels[i + 3];
            for (int c = 0; c < 3 && alpha > 0; ++c) {
                pixels[i + c] = static_cast<std::uint8_t>(
                    std::min(255u, (pixels[i + c] * 255u + alpha / 2) / alpha));
            }
        }
        return pixels;
    } catch (...) {
        return {};
    }
}

HICON CreateAppIcon(int size, AppIconKind kind) noexcept {
    const std::vector<std::uint8_t> pixels = RenderAppIcon(size, kind);
    if (pixels.empty()) {
        return nullptr;
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;  // de haut en bas
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
    HICON icon = nullptr;
    if (color && bits && mask) {
        std::memcpy(bits, pixels.data(), pixels.size());
        ICONINFO parts{TRUE, 0, 0, mask, color};
        icon = CreateIconIndirect(&parts);
    }
    if (color) {
        DeleteObject(color);
    }
    if (mask) {
        DeleteObject(mask);
    }
    return icon;
}

}  // namespace seventaskbar
