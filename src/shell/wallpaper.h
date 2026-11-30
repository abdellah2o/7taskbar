#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/geometry.h"

namespace seventaskbar {

// Une zone de l'écran telle que le fond d'écran la peint : pixels BGRA opaques,
// ligne après ligne.
struct WallpaperStrip {
    Rect area;  // pixels d'écran
    std::vector<std::uint8_t> pixels;
    std::uint64_t id = 0;  // change à chaque lecture

    int width() const noexcept { return area.right - area.left; }
    int height() const noexcept { return area.bottom - area.top; }
};

// Reproduit la zone `area` de l'écran `monitor` à partir de l'image du fond
// d'écran, de son ajustement et de la couleur de fond. Renvoie nullopt si
// l'image ne peut pas être lue (Windows à la une, fichier disparu...).
std::optional<WallpaperStrip> ReadWallpaper(const Rect& monitor, const Rect& area) noexcept;

// Empreinte bon marché des réglages du fond d'écran (registre et dates des
// fichiers), relue régulièrement pour suivre les changements, diaporama compris.
std::wstring WallpaperFingerprint() noexcept;

}  // namespace seventaskbar
