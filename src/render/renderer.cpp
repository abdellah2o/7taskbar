#include "render/renderer.h"

#include <algorithm>
#include <cmath>

#include <unordered_set>
#include <utility>

#include "render/bar_background.h"
#include "core/start_button.h"
#include "render/metrics.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {

void Renderer::Discard() noexcept {
    iconCache_.clear();
    backdrop_.Reset();
    glass_.Reset();
    surface_.Discard();
}

bool Renderer::Draw(HWND window, int width, int height, const BarVisual& visual,
                    GlowText& text) {
    return surface_.Draw(window, width, height, [&](ID2D1DeviceContext* context) {
        if (cacheGeneration_ != surface_.generation()) {
            iconCache_.clear();
            glass_.Reset();
            cacheGeneration_ = surface_.generation();
        }
        ID2D1Bitmap1* behind =
            backdrop_.Get(context, surface_.generation(), visual.wallpaper, visual.blurSigma,
                          visual.barLeft, visual.barTop, width, height);
        const float line = LineWidth(visual.dpi);
        const float barHeight = static_cast<float>(height);
        const auto& zone = visual.notification.items;
        const int zoneLeft = zone.empty() ? width : zone.front().item.bounds.left;
        const int stop = !zone.empty() && zone.back().item.kind == ZoneKind::ShowDesktop
                             ? zone.back().item.bounds.left
                             : 0;
        PaintBarBackground(context, static_cast<float>(width), barHeight, line,
                           visual.colorization, visual.strength, behind, glass_,
                           BarEndsFor(visual.startZoneWidth, zoneLeft, stop, visual.dpi),
                           visual.dpi);
        if (visual.startZoneWidth > 0 && visual.startImage) {
            PaintStartImage(context, visual, height);
        } else if (visual.startZoneWidth > 0) {
            DrawOrb(context,
                    D2D1::Point2F(StartButtonCenter(visual.startZoneWidth, visual.dpi),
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

void Renderer::PaintStartImage(ID2D1DeviceContext* context, const BarVisual& visual,
                               int barHeight) {
    const IconImage& image = *visual.startImage;
    ID2D1Bitmap1* bitmap = IconBitmap(context, image);
    if (!bitmap) {
        return;
    }
    const int width = static_cast<int>(image.width);
    const int height = static_cast<int>(image.height);
    const Rect normal = StartButtonFrame(width, height, 0);
    const Size size = FitStartButton(normal.right - normal.left, normal.bottom - normal.top,
                                     visual.startZoneWidth, barHeight);
    // Calée sur des pixels entiers pour rester nette.
    const float left = std::floor(StartButtonCenter(visual.startZoneWidth, visual.dpi) -
                                  static_cast<float>(size.width) * 0.5f);
    const float top = std::floor(static_cast<float>(barHeight - size.height) * 0.5f);
    const D2D1_RECT_F target = D2D1::RectF(left, top, left + static_cast<float>(size.width),
                                           top + static_cast<float>(size.height));
    // À taille d'origine, pas de rééchantillonnage : l'image reste nette.
    const D2D1_INTERPOLATION_MODE mode =
        size.width == normal.right - normal.left ? D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR
                                                 : D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC;
    // L'état normal, puis le survol et l'appui en fondu par-dessus.
    const std::pair<int, float> layers[] = {
        {0, 1.0f}, {1, visual.orbHover}, {2, visual.orbPress}};
    for (const auto& [state, opacity] : layers) {
        if (opacity <= 0.0f) {
            continue;
        }
        const Rect source = StartButtonFrame(width, height, state);
        const D2D1_RECT_F from = D2D1::RectF(
            static_cast<float>(source.left), static_cast<float>(source.top),
            static_cast<float>(source.right), static_cast<float>(source.bottom));
        context->DrawBitmap(bitmap, target, std::min(opacity, 1.0f), mode, &from);
    }
}

void Renderer::PaintButtons(ID2D1DeviceContext* context, const BarVisual& visual,
                            float line, GlowText& text) {
    std::unordered_set<std::uint64_t> used;
    if (visual.startImage) {
        used.insert(visual.startImage->id);
    }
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
            const D2D1_RECT_F box = D2D1::RectF(x, y, x + trayIconSize, y + trayIconSize);
            // Survolée : très léger halo noir diffus, comme les indicateurs.
            DrawIconHalo(context, bitmap, box, static_cast<float>(visual.dpi) / 96.0f,
                         item.hover ? 1.0f : 0.0f);
            context->DrawBitmap(bitmap, box, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
        }
    }
    // Libère les icônes des boutons disparus.
    std::erase_if(iconCache_,
                  [&used](const auto& entry) { return !used.contains(entry.first); });
}

}  // namespace seventaskbar
