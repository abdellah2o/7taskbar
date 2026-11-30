#pragma once

#include <d2d1_1.h>

namespace seventaskbar {

enum class OrbState { Normal, Hover, Pressed };

// Bouton Démarrer interne : un visuel original dessiné par code.
void DrawOrb(ID2D1DeviceContext* context, D2D1_POINT_2F center, float radius,
             OrbState state) noexcept;

}  // namespace seventaskbar
