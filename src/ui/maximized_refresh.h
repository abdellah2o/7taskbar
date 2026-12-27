#pragma once

namespace seventaskbar {

// Une application fondée sur Chromium ne redemande s'il existe une barre masquée
// que lorsqu'elle recalcule son cadre. Une fenêtre agrandie avant que 7taskbar
// réponde à cette question garde donc ses 2 px vides (KeepsAutoHideGap,
// core/appbar_protocol.h). On demande à ces fenêtres, et à elles seules, de
// recalculer leur cadre : ni déplacement, ni changement de taille, d'ordre ou
// d'activation. N'attend pas les autres programmes.
void RefreshMaximizedWindows() noexcept;

}  // namespace seventaskbar
