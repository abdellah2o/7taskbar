#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstdint>

#include "core/aero_glass.h"

namespace seventaskbar {

// Le verre de Windows 7 devant `behind`, déjà flouté. `effect` est créé au besoin et
// gardé par l'appelant, à jeter avec le périphérique. Renvoie nullptr en cas d'échec.
Microsoft::WRL::ComPtr<ID2D1Image> AeroGlassImage(
    ID2D1DeviceContext* context, Microsoft::WRL::ComPtr<ID2D1Effect>& effect,
    ID2D1Bitmap* behind, std::uint32_t colorization, const AeroGlass& glass) noexcept;

}  // namespace seventaskbar
