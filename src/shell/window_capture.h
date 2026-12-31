#pragma once

#include <memory>

#include "shell/capture_thread.h"

namespace seventaskbar {

// Capture par l'API de capture de fenêtres de Windows (Windows.Graphics.Capture) : une
// session par fenêtre, sans bordure de capture ni curseur. Seule la partie de chaque
// fenêtre qui recouvre la zone demandée est copiée en mémoire. Rien n'est enregistré
// ni envoyé. La barre n'a pas à être cachée des captures, contrairement à une capture
// d'écran.
std::unique_ptr<CaptureEngine> CreateWindowCaptureEngine();

}  // namespace seventaskbar
