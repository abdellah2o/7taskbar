#pragma once

#include <windows.h>

#include <wincodec.h>
#include <wrl/client.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/color.h"

namespace seventaskbar {

// Icône en pixels BGRA à alpha prémultiplié, indépendante du périphérique.
struct IconImage {
    std::uint64_t id = 0;  // unique, sert de clé au cache du rendu
    unsigned width = 0;
    unsigned height = 0;
    std::vector<std::uint32_t> pixels;
    Rgba glow;  // teinte du halo de survol
};

using IconPtr = std::shared_ptr<const IconImage>;

// Identifiant d'image nouveau, unique dans tout le processus. Toute source
// d'IconImage (boutons, icônes hébergées, bouton Démarrer) doit l'utiliser : le
// cache du rendu est commun, deux images de même identifiant s'y confondraient.
std::uint64_t NewIconId() noexcept;

// Image faite de pixels BGRA à alpha prémultiplié, ou nullptr si leur nombre ne
// correspond pas à la taille.
IconPtr IconFromPixels(unsigned width, unsigned height, std::vector<std::uint32_t> pixels);

// Où l'icône d'une fenêtre doit être cherchée. COM doit être initialisé.
struct WindowIdentity {
    bool packaged = false;  // application empaquetée (UWP, MSIX)
    std::wstring appUserModelId;
    std::wstring executablePath;
    // Commande de relance indiquée par la fenêtre, le plus souvent vide.
    std::wstring relaunchCommand;
};

WindowIdentity IdentifyWindow(HWND window);

// Icône fournie par la fenêtre ou sa classe, ou nullptr.
HICON QueryWindowIcon(HWND window) noexcept;

class IconLoader {
public:
    IconLoader() noexcept;

    // Une image plus grande que `maxSize` est réduite, proportions gardées
    // (0 : taille d'origine).
    IconPtr FromIcon(HICON icon, unsigned maxSize = 0);
    // `parsingName` : chemin, ou shell:AppsFolder\<AUMID>.
    IconPtr FromShellItem(const std::wstring& parsingName, int size);

private:
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory_;
};

}  // namespace seventaskbar
