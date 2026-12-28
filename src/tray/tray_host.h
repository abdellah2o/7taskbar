#pragma once

#include <windows.h>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/geometry.h"
#include "core/tray_icons.h"
#include "shell/icons.h"

namespace seventaskbar {

// EXPÉRIMENTAL, API NON DOCUMENTÉE (voir docs/tray-research.md).
//
// Hôte « miroir » de la zone de notification : une fenêtre invisible de classe
// Shell_TrayWnd, placée devant celle de Windows, copie les messages des icônes
// et retransmet TOUT à la vraie barre. Celle-ci reste donc à jour, et la
// détruire suffit à revenir à la normale.
//
// À créer avec std::make_shared. Pendant qu'un message est retransmis à la vraie
// barre, d'autres messages arrivent, et l'un d'eux peut demander l'arrêt (redémarrage
// de l'Explorateur) : le traitement en cours garde alors l'objet en vie.
class TrayHost : public std::enable_shared_from_this<TrayHost> {
public:
    struct Icon {
        std::uint64_t key = 0;
        std::wstring tip;
        IconPtr image;
        // Pour retrouver le réglage de Windows (affichée ou derrière la flèche).
        std::wstring path;  // programme propriétaire
        std::uint32_t id = 0;
        bool hasGuid = false;
        std::array<std::uint8_t, 16> guid{};
    };

    TrayHost() = default;
    ~TrayHost() { Stop(); }
    TrayHost(const TrayHost&) = delete;
    TrayHost& operator=(const TrayHost&) = delete;

    // `onChange` est appelé quand la liste des icônes change.
    bool Start(HINSTANCE instance, const Rect& barRect,
               std::function<void()> onChange) noexcept;
    // Ferme la fenêtre et oublie les icônes. `onChange` n'est plus appelé ensuite,
    // même si un message était en cours de traitement.
    void Stop() noexcept;
    bool running() const noexcept { return window_ != nullptr; }

    // Demande aux applications de redéposer leurs icônes (message
    // TaskbarCreated, envoyé à toutes les fenêtres de premier niveau).
    static void AskForIcons() noexcept;

    // Garde la fenêtre devant la vraie barre, à l'emplacement de la nôtre : des
    // applications s'en servent pour placer leurs menus.
    void Place(const Rect& barRect) noexcept;
    // Retire les icônes des applications disparues. Renvoie true s'il y en avait.
    bool Prune() noexcept;

    std::vector<Icon> VisibleIcons() const;
    // Transmet un évènement de souris à l'application propriétaire de l'icône.
    // `anchor` : point à l'écran.
    void SendMouse(std::uint64_t key, UINT message, POINT anchor) noexcept;

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT OnCopyData(WPARAM wParam, LPARAM lParam) noexcept;
    LRESULT Forward(UINT message, WPARAM wParam, LPARAM lParam) const noexcept;

    // Application propriétaire de la fenêtre d'une icône, relevée à son dépôt.
    struct Owner {
        std::uint32_t window = 0;
        DWORD process = 0;
        std::wstring path;  // exécutable, vide s'il est illisible
    };
    static Owner OwnerOf(std::uint32_t window);

    HWND window_ = nullptr;
    HWND notifyChild_ = nullptr;
    HINSTANCE instance_ = nullptr;
    std::function<void()> onChange_;
    TrayIconList list_;
    std::unordered_map<std::uint64_t, IconPtr> images_;
    std::unordered_map<std::uint64_t, Owner> owners_;
    IconLoader loader_;
};

}  // namespace seventaskbar
