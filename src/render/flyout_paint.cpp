#include "render/flyout_paint.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "core/geometry.h"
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

D2D1_RECT_F Inset(const D2D1_RECT_F& r, float by) noexcept {
    return D2D1::RectF(r.left + by, r.top + by, r.right - by, r.bottom - by);
}

void PaintBackground(ID2D1DeviceContext* context, const D2D1_RECT_F& panel, float line,
                     std::uint32_t colorization) noexcept {
    ComPtr<ID2D1SolidColorBrush> brush;
    const float r = static_cast<float>((colorization >> 16) & 0xFFu) / 255.0f;
    const float g = static_cast<float>((colorization >> 8) & 0xFFu) / 255.0f;
    const float b = static_cast<float>(colorization & 0xFFu) / 255.0f;
    if (FAILED(context->CreateSolidColorBrush(D2D1::ColorF(r, g, b, 0.55f), &brush))) {
        return;
    }
    context->FillRectangle(panel, brush.Get());
    const D2D1_GRADIENT_STOP shade[] = {
        {0.0f, Black(0.28f)},
        {1.0f, Black(0.52f)},
    };
    if (const auto gradient = VerticalGradient(context, panel.top, panel.bottom, shade)) {
        context->FillRectangle(panel, gradient.Get());
    }
    const D2D1_GRADIENT_STOP sheen[] = {
        {0.0f, White(0.20f)},
        {1.0f, White(0.02f)},
    };
    const float middle = panel.top + (panel.bottom - panel.top) * 0.3f;
    if (const auto gradient = VerticalGradient(context, panel.top, middle, sheen)) {
        context->FillRectangle(
            D2D1::RectF(panel.left, panel.top, panel.right, middle), gradient.Get());
    }
    brush->SetColor(Black(0.65f));
    context->DrawRoundedRectangle(
        D2D1::RoundedRect(Inset(panel, line * 0.5f), line * 5.0f, line * 5.0f), brush.Get(),
        line);
    brush->SetColor(White(0.45f));
    context->DrawRoundedRectangle(
        D2D1::RoundedRect(Inset(panel, line * 1.5f), line * 4.0f, line * 4.0f), brush.Get(),
        line);
}

void PaintCellHighlight(ID2D1DeviceContext* context, const D2D1_RECT_F& cell, float line,
                        float strength) noexcept {
    const D2D1_ROUNDED_RECT shape =
        D2D1::RoundedRect(Inset(cell, line), line * 3.0f, line * 3.0f);
    const D2D1_GRADIENT_STOP fill[] = {
        {0.0f, White(0.34f * strength)},
        {0.5f, White(0.12f * strength)},
        {1.0f, White(0.20f * strength)},
    };
    if (const auto gradient = VerticalGradient(context, cell.top, cell.bottom, fill)) {
        context->FillRoundedRectangle(shape, gradient.Get());
    }
    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(context->CreateSolidColorBrush(White(0.65f * strength), &brush))) {
        context->DrawRoundedRectangle(shape, brush.Get(), line);
    }
}

void PaintCloseButton(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                      bool hover) noexcept {
    const float light = hover ? 0.16f : 0.0f;
    const D2D1_GRADIENT_STOP red[] = {
        {0.0f, D2D1::ColorF(0.86f + light, 0.45f + light, 0.38f + light)},
        {0.5f, D2D1::ColorF(0.74f + light, 0.20f + light, 0.12f + light)},
        {1.0f, D2D1::ColorF(0.60f + light, 0.12f + light, 0.07f + light)},
    };
    const D2D1_ROUNDED_RECT shape = D2D1::RoundedRect(box, line * 2.5f, line * 2.5f);
    if (const auto gradient = VerticalGradient(context, box.top, box.bottom, red)) {
        context->FillRoundedRectangle(shape, gradient.Get());
    }
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(White(0.7f), &brush))) {
        return;
    }
    context->DrawRoundedRectangle(shape, brush.Get(), line);
    brush->SetColor(White(1.0f));
    const float inset = (box.right - box.left) * 0.30f;
    const D2D1_RECT_F cross = Inset(box, inset);
    context->DrawLine(D2D1::Point2F(cross.left, cross.top),
                      D2D1::Point2F(cross.right, cross.bottom), brush.Get(), line * 1.8f);
    context->DrawLine(D2D1::Point2F(cross.right, cross.top),
                      D2D1::Point2F(cross.left, cross.bottom), brush.Get(), line * 1.8f);
}

}  // namespace

bool GlowText::Prepare(int dpi) noexcept {
    if (!factory_ &&
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(factory_.GetAddressOf())))) {
        return false;
    }
    if (!format_ || formatDpi_ != dpi) {
        format_.Reset();
        // 9 pt = 12 unités à 96 DPI ; le contexte dessine en pixels physiques.
        const float size = 12.0f * static_cast<float>(dpi) / 96.0f;
        if (FAILED(factory_->CreateTextFormat(
                L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, size, L"", &format_))) {
            return false;
        }
        format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        ComPtr<IDWriteInlineObject> ellipsis;
        const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        if (SUCCEEDED(factory_->CreateEllipsisTrimmingSign(format_.Get(), &ellipsis))) {
            format_->SetTrimming(&trimming, ellipsis.Get());
        }
        formatDpi_ = dpi;
        cache_.clear();
    }
    return true;
}

float GlowText::Measure(const std::wstring& text, int dpi) noexcept {
    ComPtr<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS metrics{};
    if (!Prepare(dpi) ||
        FAILED(format_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING)) ||
        FAILED(factory_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()),
                                          format_.Get(), 4096.0f, 256.0f, &layout)) ||
        FAILED(layout->GetMetrics(&metrics))) {
        return 0.0f;
    }
    return metrics.widthIncludingTrailingWhitespace;
}

void GlowText::Draw(ID2D1DeviceContext* context, const std::wstring& text,
                    const D2D1_RECT_F& box, int dpi, TextAlign align) noexcept {
    if (!Prepare(dpi)) {
        return;
    }
    format_->SetTextAlignment(align == TextAlign::Center ? DWRITE_TEXT_ALIGNMENT_CENTER
                                                         : DWRITE_TEXT_ALIGNMENT_LEADING);
    const float margin = std::ceil(LineWidth(dpi) * 2.0f);
    const auto width = static_cast<UINT32>(std::max(1.0f, std::ceil(box.right - box.left)));
    const auto height = static_cast<UINT32>(std::max(1.0f, std::ceil(box.bottom - box.top)));
    try {
        ComPtr<ID2D1Device> device;
        context->GetDevice(&device);
        if (device != cacheDevice_) {
            cache_.clear();
            cacheDevice_ = device;
        }
        ComPtr<ID2D1Bitmap> bitmap;
        for (const Cached& entry : cache_) {
            if (entry.width == width && entry.height == height && entry.align == align &&
                entry.text == text) {
                bitmap = entry.bitmap;
                break;
            }
        }
        if (!bitmap) {
            ComPtr<ID2D1BitmapRenderTarget> offscreen;
            const D2D1_SIZE_F size =
                D2D1::SizeF(static_cast<float>(width) + 2.0f * margin,
                            static_cast<float>(height) + 2.0f * margin);
            if (FAILED(context->CreateCompatibleRenderTarget(size, &offscreen))) {
                return;
            }
            offscreen->BeginDraw();
            offscreen->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
            Render(offscreen.Get(), text,
                   D2D1::RectF(margin, margin, margin + static_cast<float>(width),
                               margin + static_cast<float>(height)),
                   dpi);
            if (FAILED(offscreen->EndDraw()) || FAILED(offscreen->GetBitmap(&bitmap))) {
                return;
            }
            if (cache_.size() >= 48) {
                cache_.clear();
            }
            cache_.push_back({text, width, height, align, bitmap});
        }
        // Position entière : le texte reste net.
        const float x = std::floor(box.left) - margin;
        const float y = std::floor(box.top) - margin;
        const D2D1_SIZE_F size = bitmap->GetSize();
        context->DrawBitmap(bitmap.Get(),
                            D2D1::RectF(x, y, x + size.width, y + size.height));
    } catch (...) {
    }
}

void GlowText::Render(ID2D1RenderTarget* target, const std::wstring& text,
                      const D2D1_RECT_F& box, int dpi) noexcept {
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(target->CreateSolidColorBrush(Black(0.16f), &brush))) {
        return;
    }
    const UINT32 length = static_cast<UINT32>(text.size());
    const float line = LineWidth(dpi);
    // Lueur sombre : le texte répété tout autour, à faible opacité.
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    for (int ring = 1; ring <= 2; ++ring) {
        const float d = line * static_cast<float>(ring);
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                if (dx != 0 || dy != 0) {
                    const D2D1_RECT_F shifted = D2D1::RectF(
                        box.left + static_cast<float>(dx) * d,
                        box.top + static_cast<float>(dy) * d,
                        box.right + static_cast<float>(dx) * d,
                        box.bottom + static_cast<float>(dy) * d);
                    target->DrawText(text.c_str(), length, format_.Get(), shifted,
                                     brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
                }
            }
        }
    }
    brush->SetColor(White(1.0f));
    target->DrawText(text.c_str(), length, format_.Get(), box, brush.Get(),
                     D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void PaintFlyout(ID2D1DeviceContext* context, const FlyoutVisual& visual, float width,
                 float height, GlowText& text) noexcept {
    const float line = LineWidth(visual.dpi);
    PaintBackground(context, D2D1::RectF(0.0f, 0.0f, width, height), line,
                    visual.colorization);
    for (const FlyoutItemVisual& item : visual.items) {
        if (item.hover || item.active) {
            PaintCellHighlight(context, ToF(item.cell.cell), line,
                               item.hover ? 1.0f : 0.55f);
        }
        D2D1_RECT_F title = ToF(item.cell.title);
        if (item.hover) {
            title.right = static_cast<float>(item.cell.close.left) - line * 4.0f;
            PaintCloseButton(context, ToF(item.cell.close), line, item.closeHover);
        }
        text.Draw(context, item.title, title, visual.dpi);
    }
}

void PaintGlassOutline(ID2D1DeviceContext* context, const D2D1_RECT_F& rect,
                       float line) noexcept {
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(context->CreateSolidColorBrush(D2D1::ColorF(0.75f, 0.88f, 1.0f, 0.07f),
                                              &brush))) {
        return;
    }
    const D2D1_ROUNDED_RECT shape =
        D2D1::RoundedRect(Inset(rect, line), line * 6.0f, line * 6.0f);
    context->FillRoundedRectangle(shape, brush.Get());
    brush->SetColor(Black(0.45f));
    context->DrawRoundedRectangle(shape, brush.Get(), line * 2.0f);
    brush->SetColor(White(0.75f));
    context->DrawRoundedRectangle(
        D2D1::RoundedRect(Inset(rect, line * 2.5f), line * 5.0f, line * 5.0f), brush.Get(),
        line);
}

}  // namespace seventaskbar
