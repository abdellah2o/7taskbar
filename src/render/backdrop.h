#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstdint>

#include "core/geometry.h"
#include "shell/wallpaper.h"

namespace seventaskbar {

// Fond d'écran flouté pour une zone de l'écran (la barre, le panneau des
// miniatures), à dessiner sous le verre. Le résultat est gardé tant que
// l'image, le flou, la zone et le périphérique ne changent pas ; seule la zone
// affichée est calculée.
class BackdropCache {
public:
    // `generation` : celle de la surface (bitmaps à recréer quand elle change).
    // `sigma` : écart type du flou en pixels, 0 = net. Renvoie nullptr sans image.
    ID2D1Bitmap1* Get(ID2D1DeviceContext* context, std::uint64_t generation,
                      const WallpaperStrip* strip, float sigma, int left, int top, int width,
                      int height) noexcept;
    void Reset() noexcept;

private:
    struct Key {
        std::uint64_t generation = 0;
        std::uint64_t strip = 0;
        float sigma = 0.0f;
        int left = 0;
        int top = 0;
        int width = 0;
        int height = 0;
        friend bool operator==(const Key&, const Key&) = default;
    };
    Key key_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> result_;
    // La partie utile de l'image (zone demandée et marge du flou), envoyée une
    // fois tant qu'elle couvre les demandes suivantes.
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> source_;
    Rect sourceRect_;  // pixels d'écran
    std::uint64_t sourceStrip_ = 0;
    std::uint64_t sourceGeneration_ = 0;
};

}  // namespace seventaskbar
