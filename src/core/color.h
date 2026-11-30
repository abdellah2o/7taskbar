#pragma once

#include <cstdint>

namespace seventaskbar {

struct Rgba {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
};

// Teinte du verre à partir de la couleur de colorisation (0xAARRGGBB).
// L'opacité système est ignorée au profit d'une opacité propre à la barre.
constexpr Rgba GlassTint(std::uint32_t argb, float opacity) noexcept {
    const auto channel = [argb](int shift) {
        return static_cast<float>((argb >> shift) & 0xFFu) / 255.0f;
    };
    return {channel(16), channel(8), channel(0), opacity};
}

// Couleur au format COLORREF de Windows (0x00BBGGRR), telle qu'Open-Shell
// l'enregistre, en 0xFFRRGGBB.
constexpr std::uint32_t ColorRefToArgb(std::uint32_t colorRef) noexcept {
    return 0xFF000000u | ((colorRef & 0xFFu) << 16) | (colorRef & 0xFF00u) |
           ((colorRef >> 16) & 0xFFu);
}

// Assombrit une couleur 0xAARRGGBB (facteur de 0 à 1), alpha conservé.
constexpr std::uint32_t ScaleColor(std::uint32_t argb, float factor) noexcept {
    const auto channel = [argb, factor](int shift) {
        const float value = static_cast<float>((argb >> shift) & 0xFFu) * factor + 0.5f;
        return static_cast<std::uint32_t>(value < 0.0f ? 0.0f : value > 255.0f ? 255.0f : value)
               << shift;
    };
    return (argb & 0xFF000000u) | channel(16) | channel(8) | channel(0);
}

}  // namespace seventaskbar
