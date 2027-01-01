#pragma once

#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <string>

namespace seventaskbar {

enum class PanelAlign { Left, Center, Right };

// Texte des fenêtres du volume et du calendrier : Segoe UI 9 points, sur le panneau
// blanc opaque, lissé comme le reste de Windows (ClearType s'il est activé).
class PanelText {
public:
    // Une ligne, ou plusieurs séparées par \n. `box` en pixels ; la première ligne
    // commence en haut.
    void Draw(ID2D1DeviceContext* context, const std::wstring& text, const D2D1_RECT_F& box,
              int dpi, const D2D1_COLOR_F& color, PanelAlign align,
              bool underline = false) noexcept;
    // Dans un calque à moitié transparent, ClearType ne dessine rien : lissage en gris.
    void SetLayered(bool layered) noexcept { layered_ = layered; }

private:
    bool Prepare(int dpi) noexcept;

    Microsoft::WRL::ComPtr<IDWriteFactory> factory_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> format_;
    int dpi_ = 0;
    bool layered_ = false;
};

}  // namespace seventaskbar
