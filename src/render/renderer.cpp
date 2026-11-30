#include "render/renderer.h"

#include <unordered_set>
#include <utility>

#include "render/bar_background.h"
#include "render/metrics.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {

void Renderer::Discard() noexcept {
    iconCache_.clear();
    surface_.Discard();
}

bool Renderer::Draw(HWND window, int width, int height, const BarVisual& visual,
                    GlowText& text) {
    return surface_.Draw(window, width, height, [&](ID2D1DeviceContext* context) {
        if (cacheGeneration_ != surface_.generation()) {
            iconCache_.clear();
            cacheGeneration_ = surface_.generation();
        }
        const float line = LineWidth(visual.dpi);
        const float barHeight = static_cast<float>(height);
        PaintBarBackground(context, static_cast<float>(width), barHeight, line,
                           visual.colorization, visual.strength);
        if (visual.startZoneWidth > 0) {
            DrawOrb(context,
                    D2D1::Point2F(static_cast<float>(visual.startZoneWidth) * 0.5f,
                                  barHeight * 0.5f),
                    barHeight * kOrbRadiusRatio, visual.orb);
        }
        PaintNotificationArea(context, visual.notification, visual.dpi, text);
        PaintButtons(context, visual, line, text);
    });
}

ID2D1Bitmap1* Renderer::IconBitmap(ID2D1DeviceContext* context, const IconImage& icon) {
    const auto cached = iconCache_.find(icon.id);
    if (cached != iconCache_.end()) {
        return cached->second.Get();
    }
    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> bitmap;
    if (FAILED(context->CreateBitmap(D2D1::SizeU(icon.width, icon.height),
                                     icon.pixels.data(), icon.width * 4, properties,
                                     &bitmap))) {
        return nullptr;
    }
    return iconCache_.emplace(icon.id, std::move(bitmap)).first->second.Get();
}

void Renderer::PaintButtons(ID2D1DeviceContext* context, const BarVisual& visual,
                            float line, GlowText& text) {
    std::unordered_set<std::uint64_t> used;
    for (const ButtonVisual& button : visual.buttons) {
        ID2D1Bitmap1* bitmap = nullptr;
        if (button.icon) {
            bitmap = IconBitmap(context, *button.icon);
            used.insert(button.icon->id);
        }
        DrawTaskButton(context, button, bitmap, visual.iconSize, line, &text, visual.dpi);
    }
    // Icônes hébergées de la zone de notification : 16 unités.
    const float trayIconSize = static_cast<float>((16 * visual.dpi + 48) / 96);
    for (const ZoneItemVisual& item : visual.notification.items) {
        if (item.item.kind != ZoneKind::TrayIcon || !item.icon) {
            continue;
        }
        used.insert(item.icon->id);
        if (ID2D1Bitmap1* bitmap = IconBitmap(context, *item.icon)) {
            const Rect& r = item.item.bounds;
            const float x = static_cast<float>((r.left + r.right) / 2) - trayIconSize / 2.0f;
            const float y = static_cast<float>((r.top + r.bottom) / 2) - trayIconSize / 2.0f;
            context->DrawBitmap(bitmap, D2D1::RectF(x, y, x + trayIconSize, y + trayIconSize), 1.0f,
                                D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
        }
    }
    // Libère les icônes des boutons disparus.
    std::erase_if(iconCache_,
                  [&used](const auto& entry) { return !used.contains(entry.first); });
}

}  // namespace seventaskbar
