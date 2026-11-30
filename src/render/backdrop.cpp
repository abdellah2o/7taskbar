#include "render/backdrop.h"

#include <d2d1effects.h>

#include <cmath>

#include "core/wallpaper_layout.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {

void BackdropCache::Reset() noexcept {
    result_.Reset();
    source_.Reset();
    key_ = {};
    sourceRect_ = {};
    sourceStrip_ = 0;
    sourceGeneration_ = 0;
}

ID2D1Bitmap1* BackdropCache::Get(ID2D1DeviceContext* context, std::uint64_t generation,
                                 const WallpaperStrip* strip, float sigma, int left, int top,
                                 int width, int height) noexcept {
    if (!strip || strip->width() <= 0 || strip->height() <= 0 || width <= 0 || height <= 0 ||
        strip->pixels.size() !=
            static_cast<std::size_t>(strip->width()) * strip->height() * 4) {
        return nullptr;
    }
    const Key key{generation, strip->id, sigma, left, top, width, height};
    if (result_ && key == key_) {
        return result_.Get();
    }
    result_.Reset();

    const D2D1_PIXEL_FORMAT format =
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    // La zone et ce que le flou va y chercher autour (trois écarts types) : le
    // reste de l'image (tout l'écran pour le fond d'écran) n'est pas envoyé.
    const int margin = static_cast<int>(std::ceil(3.0f * sigma)) + 2;
    const Rect needed = Intersect(
        {left - margin, top - margin, left + width + margin, top + height + margin},
        strip->area);
    if (needed.right <= needed.left || needed.bottom <= needed.top) {
        return nullptr;
    }
    const bool covered = needed.left >= sourceRect_.left && needed.top >= sourceRect_.top &&
                         needed.right <= sourceRect_.right &&
                         needed.bottom <= sourceRect_.bottom;
    if (!source_ || sourceStrip_ != strip->id || sourceGeneration_ != generation ||
        !covered) {
        source_.Reset();
        const std::size_t stride = static_cast<std::size_t>(strip->width()) * 4;
        const std::uint8_t* first =
            strip->pixels.data() +
            static_cast<std::size_t>(needed.top - strip->area.top) * stride +
            static_cast<std::size_t>(needed.left - strip->area.left) * 4;
        if (FAILED(context->CreateBitmap(
                D2D1::SizeU(static_cast<UINT32>(needed.right - needed.left),
                            static_cast<UINT32>(needed.bottom - needed.top)),
                first, static_cast<UINT32>(stride),
                D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, format), &source_))) {
            return nullptr;
        }
        sourceRect_ = needed;
        sourceStrip_ = strip->id;
        sourceGeneration_ = generation;
    }
    ComPtr<ID2D1Bitmap1> result;
    if (FAILED(context->CreateBitmap(
            D2D1::SizeU(static_cast<UINT32>(width), static_cast<UINT32>(height)), nullptr, 0,
            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format), &result))) {
        return nullptr;
    }
    // Les bords de l'écran sont prolongés : sans cela, le flou y mélangerait du
    // noir transparent (et une zone qui déborde de l'écran resterait vide).
    ComPtr<ID2D1Effect> border;
    if (FAILED(context->CreateEffect(CLSID_D2D1Border, &border))) {
        return nullptr;
    }
    border->SetInput(0, source_.Get());
    border->SetValue(D2D1_BORDER_PROP_EDGE_MODE_X, D2D1_BORDER_EDGE_MODE_CLAMP);
    border->SetValue(D2D1_BORDER_PROP_EDGE_MODE_Y, D2D1_BORDER_EDGE_MODE_CLAMP);
    ComPtr<ID2D1Image> image;
    ComPtr<ID2D1Effect> blur;
    if (sigma > 0.0f) {
        if (FAILED(context->CreateEffect(CLSID_D2D1GaussianBlur, &blur))) {
            return nullptr;
        }
        blur->SetInputEffect(0, border.Get());
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, sigma);
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION,
                       D2D1_GAUSSIANBLUR_OPTIMIZATION_QUALITY);
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
        blur->GetOutput(&image);
    } else {
        border->GetOutput(&image);
    }

    ComPtr<ID2D1Image> previous;
    context->GetTarget(&previous);
    context->SetTarget(result.Get());
    context->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f));
    // Seule la zone demandée, en coordonnées de la partie envoyée.
    const D2D1_RECT_F zone = D2D1::RectF(
        static_cast<float>(left - sourceRect_.left), static_cast<float>(top - sourceRect_.top),
        static_cast<float>(left - sourceRect_.left + width),
        static_cast<float>(top - sourceRect_.top + height));
    context->DrawImage(image.Get(), D2D1::Point2F(0.0f, 0.0f), zone,
                       D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                       D2D1_COMPOSITE_MODE_SOURCE_COPY);
    context->SetTarget(previous.Get());

    result_ = std::move(result);
    key_ = key;
    return result_.Get();
}

}  // namespace seventaskbar
