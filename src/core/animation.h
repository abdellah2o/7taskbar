#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace seventaskbar {

// Valeur entre 0 et 1 qui rejoint sa cible à vitesse constante.
struct Fade {
    float value = 0.0f;
    float target = 0.0f;

    constexpr bool moving() const noexcept { return value != target; }

    // `inMs` : durée de 0 à 1 ; `outMs` : durée de 1 à 0.
    constexpr void Step(float elapsedMs, float inMs, float outMs) noexcept {
        if (value < target) {
            value = std::min(target, value + elapsedMs / inMs);
        } else if (value > target) {
            value = std::max(target, value - elapsedMs / outMs);
        }
    }
};

// Ramène un décalage vers zéro en douceur (glissement des boutons). La durée
// `tauMs` est celle au bout de laquelle il reste environ 37 % du décalage.
inline float Decay(float offset, float elapsedMs, float tauMs) noexcept {
    const float next = offset * std::exp(-elapsedMs / tauMs);
    return std::abs(next) < 0.5f ? 0.0f : next;
}

// Demande d'attention : quelques pulsations puis un orange fixe.
inline constexpr float kAttentionPeriodMs = 1000.0f;
inline constexpr int kAttentionPulses = 6;
inline constexpr float kAttentionDurationMs = kAttentionPeriodMs * kAttentionPulses;
inline constexpr float kAttentionLow = 0.2f;

// Intensité de l'orange, `elapsedMs` après le début de la demande.
inline float AttentionLevel(float elapsedMs) noexcept {
    if (elapsedMs >= kAttentionDurationMs) {
        return 1.0f;
    }
    const float phase = std::max(0.0f, elapsedMs) / kAttentionPeriodMs;
    const float wave = 0.5f - 0.5f * std::cos(2.0f * std::numbers::pi_v<float> * phase);
    return kAttentionLow + (1.0f - kAttentionLow) * wave;
}

}  // namespace seventaskbar
