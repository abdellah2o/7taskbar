#pragma once

#include <algorithm>

#include "core/geometry.h"

namespace seventaskbar {

// Ajustement du fond d'écran, dans l'ordre de DESKTOP_WALLPAPER_POSITION.
enum class WallpaperFit { Center, Tile, Stretch, Fit, Fill, Span };

// Rectangle (en pixels d'écran) occupé par une copie de l'image. En mosaïque,
// c'est la première tuile, collée au coin haut gauche de l'écran.
// `monitor` : l'écran ; `desktop` : l'ensemble des écrans (pour Span).
constexpr Rect PlaceWallpaper(WallpaperFit fit, int imageWidth, int imageHeight,
                              const Rect& monitor, const Rect& desktop) noexcept {
    const Rect& frame = fit == WallpaperFit::Span ? desktop : monitor;
    const int frameWidth = frame.right - frame.left;
    const int frameHeight = frame.bottom - frame.top;
    if (imageWidth <= 0 || imageHeight <= 0) {
        return frame;
    }
    int width = imageWidth;
    int height = imageHeight;
    switch (fit) {
        case WallpaperFit::Tile:
            return {monitor.left, monitor.top, monitor.left + width, monitor.top + height};
        case WallpaperFit::Stretch:
            return frame;
        case WallpaperFit::Fit:
        case WallpaperFit::Fill:
        case WallpaperFit::Span: {
            // Fit : l'image entière, avec des bandes ; Fill et Span : l'écran entier,
            // l'image dépasse. Le côté qui touche le cadre le touche exactement.
            const bool byWidth =
                (static_cast<long long>(frameWidth) * imageHeight <=
                 static_cast<long long>(frameHeight) * imageWidth) == (fit == WallpaperFit::Fit);
            if (byWidth) {
                width = frameWidth;
                height = static_cast<int>(
                    (static_cast<long long>(imageHeight) * frameWidth + imageWidth / 2) /
                    imageWidth);
            } else {
                height = frameHeight;
                width = static_cast<int>(
                    (static_cast<long long>(imageWidth) * frameHeight + imageHeight / 2) /
                    imageHeight);
            }
            break;
        }
        case WallpaperFit::Center:
            break;
    }
    const int left = frame.left + (frameWidth - width) / 2;
    const int top = frame.top + (frameHeight - height) / 2;
    return {left, top, left + width, top + height};
}

constexpr Rect Intersect(const Rect& a, const Rect& b) noexcept {
    const Rect r{std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right),
                 std::min(a.bottom, b.bottom)};
    return r.left < r.right && r.top < r.bottom ? r : Rect{};
}

// Zone du fond d'écran à lire pour flouter la barre : la barre et, au-dessus,
// de quoi alimenter le flou (trois écarts types), sans sortir de l'écran.
constexpr Rect BlurSourceArea(const Rect& bar, const Rect& monitor, int sigma) noexcept {
    const int margin = 3 * std::max(sigma, 0);
    return Intersect({bar.left, bar.top - margin, bar.right, bar.bottom}, monitor);
}

}  // namespace seventaskbar
