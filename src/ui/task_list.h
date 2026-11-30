#pragma once

#include <windows.h>

#include <chrono>
#include <optional>
#include <vector>

#include "core/animation.h"
#include "shell/icons.h"
#include "shell/window_query.h"

namespace seventaskbar {

struct Task {
    HWND window = nullptr;
    IconPtr icon;
    HICON sourceIcon = nullptr;  // icône de fenêtre d'où vient `icon`
    bool packaged = false;
    Fade hover;
    // Début de la demande d'attention en cours.
    std::optional<std::chrono::steady_clock::time_point> attentionSince;
};

// Les boutons de la barre, dans leur ordre d'affichage.
class TaskList {
public:
    // Resynchronise avec les fenêtres du système. Renvoie true si l'affichage
    // doit changer.
    bool Refresh(int iconSize);
    // La fenêtre a signalé un changement : son icône est peut-être différente.
    bool RefreshIcon(HWND window, int iconSize);
    // Met à jour le bouton actif d'après la fenêtre au premier plan.
    bool UpdateActive(HWND foreground) noexcept;

    // La fenêtre clignote. Sans effet si elle est déjà active.
    bool RequestAttention(HWND window, std::chrono::steady_clock::time_point now) noexcept;
    // Met à jour les cibles des fondus d'après le bouton survolé.
    void SetHover(HWND window) noexcept;
    // Avance les animations. Renvoie true tant qu'il faut de nouvelles images.
    bool Animate(float elapsedMs, std::chrono::steady_clock::time_point now) noexcept;

    const std::vector<Task>& tasks() const noexcept { return tasks_; }
    HWND active() const noexcept { return active_; }

private:
    bool LoadIcon(Task& task, int iconSize);

    WindowEnumerator enumerator_;
    IconLoader icons_;
    std::vector<Task> tasks_;
    HWND active_ = nullptr;
};

}  // namespace seventaskbar
