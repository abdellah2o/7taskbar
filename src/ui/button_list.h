#pragma once

#include <windows.h>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/animation.h"
#include "core/groups.h"
#include "shell/icons.h"
#include "shell/window_query.h"

namespace seventaskbar {

inline HWND ToWindow(WindowId id) noexcept { return reinterpret_cast<HWND>(id); }
inline WindowId ToWindowId(HWND window) noexcept {
    return reinterpret_cast<WindowId>(window);
}

// Rythme d'images que réclament les animations en cours.
enum class FrameNeed { None, Slow, Smooth };

// Un bouton affiché : son modèle, son icône et ses animations.
struct BarButton {
    Button model;
    IconPtr icon;
    HICON sourceIcon = nullptr;  // icône de fenêtre d'où vient `icon`
    bool iconFromPin = false;
    std::wstring title;  // titre affiché en mode libellés
    Fade hover;
    Fade presence{1.0f, 1.0f};  // 0 à 1 : largeur occupée
    bool closing = false;       // disparaît : ne réagit plus
    float slide = 0.0f;         // décalage en pixels, ramené vers zéro
    std::vector<WindowId> flashing;
    std::optional<std::chrono::steady_clock::time_point> attentionSince;
};

// Les boutons de la barre, dans leur ordre d'affichage. Un bouton est désigné
// par `model.id`, stable tant qu'il existe.
class ButtonList {
public:
    // Resynchronise avec les fenêtres du système. Renvoie true si l'affichage
    // doit changer.
    bool Refresh(int iconSize);
    bool RefreshIcon(HWND window, int iconSize);
    // Relit les titres affichés. Renvoie true si l'un d'eux a changé.
    bool RefreshTitles();
    // Recharge toutes les icônes (taille modifiée).
    void ReloadIcons(int iconSize);
    void SetPins(const std::vector<Pin>& pins, int iconSize);

    // Épingle ou désépingle ; renvoie les épingles à enregistrer.
    std::vector<Pin> TogglePin(std::uint64_t id, int iconSize);
    std::vector<Pin> Pins() const;

    bool UpdateActive(HWND foreground) noexcept;
    bool RequestAttention(HWND window, std::chrono::steady_clock::time_point now);
    void SetHover(std::uint64_t id) noexcept;
    // Avance les animations.
    FrameNeed Animate(float elapsedMs, std::chrono::steady_clock::time_point now);
    // Déplace un bouton à la place d'un autre.
    void Move(std::size_t from, std::size_t to);

    const std::vector<BarButton>& buttons() const noexcept { return buttons_; }
    BarButton* Find(std::uint64_t id) noexcept;
    HWND activeWindow() const noexcept { return activeWindow_; }
    // Identité de la fenêtre, pour l'épingler ou en lancer une autre instance.
    WindowIdentity IdentityOf(HWND window);
    IconLoader& icons() noexcept { return icons_; }

private:
    std::vector<Button> LiveModels() const;
    // Reporte le nouvel ordre des modèles en gardant l'état des boutons ; ceux
    // qui disparaissent s'effacent à leur place.
    void Adopt(std::vector<Button> models, bool animate);
    bool LoadIcon(BarButton& button, int iconSize);
    std::vector<AppWindow> Identify(const std::vector<HWND>& windows,
                                    std::vector<Button>& models);

    WindowEnumerator enumerator_;
    IconLoader icons_;
    std::unordered_map<WindowId, WindowIdentity> identities_;
    std::vector<BarButton> buttons_;
    std::uint64_t nextId_ = 1;
    HWND activeWindow_ = nullptr;
    bool populated_ = false;  // pas d'animation au premier remplissage
};

}  // namespace seventaskbar
