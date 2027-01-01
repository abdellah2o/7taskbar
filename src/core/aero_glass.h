#pragma once

#include <cstdint>

#include "core/color.h"

namespace seventaskbar {

// Verre de Windows 7, mesuré sur sept fonds unis dans une machine virtuelle et retrouvé à
// une unité près (docs/calibrage-win7.md) : une part du fond flouté, une part de la
// couleur selon la luminosité de ce fond, et une part fixe de la couleur. C'est celui de
// la barre, du menu Démarrer et du cadre des fenêtres.
struct AeroGlass {
    float behind = 0.49f;
    float glow = 0.43f;
    float color = 0.08f;
};

// Luminosité d'une couleur, selon ses canaux (Rec. 709).
inline constexpr float kLumaRed = 0.2126f;
inline constexpr float kLumaGreen = 0.7152f;
inline constexpr float kLumaBlue = 0.0722f;

// `strength`, de 0 (le fond seul) à 1 (le verre de Windows 7).
constexpr AeroGlass AeroGlassFor(float strength) noexcept {
    constexpr AeroGlass full;
    return {1.0f - (1.0f - full.behind) * strength, full.glow * strength, full.color * strength};
}

// Couleur du verre (0xAARRGGBB) devant un fond uni opaque.
constexpr Rgba ThroughGlass(const Rgba& behind, std::uint32_t argb,
                            const AeroGlass& glass) noexcept {
    const Rgba c = GlassTint(argb, 1.0f);
    const float light = behind.r * kLumaRed + behind.g * kLumaGreen + behind.b * kLumaBlue;
    const float tint = glass.glow * light + glass.color;
    return {glass.behind * behind.r + tint * c.r, glass.behind * behind.g + tint * c.g,
            glass.behind * behind.b + tint * c.b, 1.0f};
}

// Le même verre quand le fond ne peut pas être lu (barre transparente) : une couche
// unie, juste pour un fond de luminosité moyenne.
constexpr Rgba GlassWithoutBehind(std::uint32_t argb, float strength) noexcept {
    const AeroGlass glass = AeroGlassFor(strength);
    const float opacity = 1.0f - glass.behind;
    if (opacity <= 0.0f) {
        return {};
    }
    const Rgba c = GlassTint(argb, 1.0f);
    const float tint = (glass.glow * 0.5f + glass.color) / opacity;
    return {c.r * tint, c.g * tint, c.b * tint, opacity};
}

}  // namespace seventaskbar
