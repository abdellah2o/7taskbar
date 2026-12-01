#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/color.h"

namespace seventaskbar {

// Pixels BGRA (0xAARRGGBB) : une composante plus grande que l'alpha est
// impossible en alpha prémultiplié. Si l'image en contient, elle est en alpha
// direct (c'est le cas de IShellItemImageFactory) : elle est convertie.
// Renvoie true si elle l'a été.
inline bool PremultiplyIfStraight(std::span<std::uint32_t> pixels) noexcept {
    const bool straight = std::any_of(pixels.begin(), pixels.end(), [](std::uint32_t p) {
        const std::uint32_t a = p >> 24;
        return ((p >> 16) & 0xFFu) > a || ((p >> 8) & 0xFFu) > a || (p & 0xFFu) > a;
    });
    if (!straight) {
        return false;
    }
    for (std::uint32_t& pixel : pixels) {
        const std::uint32_t a = pixel >> 24;
        const auto scale = [a](std::uint32_t c) { return (c * a + 127u) / 255u; };
        pixel = (a << 24) | (scale((pixel >> 16) & 0xFFu) << 16) |
                (scale((pixel >> 8) & 0xFFu) << 8) | scale(pixel & 0xFFu);
    }
    return true;
}

// Halo des icônes sans couleur franche.
inline constexpr Rgba kNeutralGlow{0.80f, 0.92f, 1.0f, 1.0f};

// Teinte la plus présente d'une icône (pixels BGRA à alpha prémultiplié, soit
// 0xAARRGGBB), portée à pleine luminosité pour servir de lumière.
inline Rgba DominantColor(std::span<const std::uint32_t> pixels) noexcept {
    constexpr int kBuckets = 24;
    struct Bucket {
        float weight = 0.0f;
        float r = 0.0f;
        float g = 0.0f;
        float b = 0.0f;
    };
    std::array<Bucket, kBuckets> buckets{};
    std::size_t opaque = 0;

    for (const std::uint32_t pixel : pixels) {
        const float a = static_cast<float>(pixel >> 24);
        if (a < 128.0f) {
            continue;
        }
        ++opaque;
        const auto channel = [pixel, a](int shift) {
            return std::min(1.0f, static_cast<float>((pixel >> shift) & 0xFFu) / a);
        };
        const float r = channel(16);
        const float g = channel(8);
        const float b = channel(0);
        const float high = std::max({r, g, b});
        const float low = std::min({r, g, b});
        // Les gris, le noir et le blanc ne donnent pas de teinte.
        if (high < 0.2f || (high - low) / high < 0.3f) {
            continue;
        }
        const float delta = high - low;
        float hue = high == r   ? (g - b) / delta
                    : high == g ? 2.0f + (b - r) / delta
                                : 4.0f + (r - g) / delta;
        if (hue < 0.0f) {
            hue += 6.0f;
        }
        const int index = static_cast<int>(hue * (kBuckets / 6.0f)) % kBuckets;
        const float weight = delta;  // saturation × luminosité
        Bucket& bucket = buckets[static_cast<std::size_t>(index)];
        bucket.weight += weight;
        bucket.r += r * weight;
        bucket.g += g * weight;
        bucket.b += b * weight;
    }

    // On regroupe chaque case avec ses voisines : une teinte à cheval sur deux
    // cases ne doit pas être pénalisée.
    Bucket best;
    for (int i = 0; i < kBuckets; ++i) {
        Bucket sum;
        for (int offset = -1; offset <= 1; ++offset) {
            const Bucket& bucket =
                buckets[static_cast<std::size_t>((i + offset + kBuckets) % kBuckets)];
            sum.weight += bucket.weight;
            sum.r += bucket.r;
            sum.g += bucket.g;
            sum.b += bucket.b;
        }
        if (sum.weight > best.weight) {
            best = sum;
        }
    }
    // Quelques pixels colorés ne suffisent pas à teinter une icône grise.
    if (opaque == 0 || best.weight < 0.03f * static_cast<float>(opaque)) {
        return kNeutralGlow;
    }
    const float r = best.r / best.weight;
    const float g = best.g / best.weight;
    const float b = best.b / best.weight;
    const float high = std::max({r, g, b});
    return {r / high, g / high, b / high, 1.0f};
}

// Icône surtout blanche (pixels à alpha prémultiplié) : beaucoup d'icônes de
// notification de Windows 11 le sont, faites pour sa barre sombre. Sur un fond
// clair, elles demandent un contour sombre. Moyenne de la luminance des pixels
// bien opaques, au-delà de `threshold` (0 à 1).
inline bool MostlyLight(std::span<const std::uint32_t> pixels,
                        float threshold = 0.8f) noexcept {
    double sum = 0.0;
    int count = 0;
    for (const std::uint32_t p : pixels) {
        const std::uint32_t a = p >> 24;
        if (a < 128u) {
            continue;
        }
        const double r = static_cast<double>((p >> 16) & 0xFFu) / a;
        const double g = static_cast<double>((p >> 8) & 0xFFu) / a;
        const double b = static_cast<double>(p & 0xFFu) / a;
        sum += 0.2126 * r + 0.7152 * g + 0.0722 * b;
        ++count;
    }
    return count > 0 && sum / count >= threshold;
}

}  // namespace seventaskbar
