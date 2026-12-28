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

}  // namespace seventaskbar
