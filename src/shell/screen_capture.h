#pragma once

#include <optional>

#include "core/geometry.h"
#include "shell/wallpaper.h"

namespace seventaskbar {

// Copie d'une zone de l'écran telle qu'elle est affichée (pixels d'écran), en
// pixels BGRA opaques. Les fenêtres exclues des captures
// (`WDA_EXCLUDEFROMCAPTURE`) n'y figurent pas : on obtient ce qu'il y a
// derrière elles. Rien n'est enregistré ni envoyé. nullopt en cas d'échec.
std::optional<WallpaperStrip> CaptureScreen(const Rect& area) noexcept;

}  // namespace seventaskbar
