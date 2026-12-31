#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <thread>
#include <vector>

#include "core/capture_watch.h"
#include "core/geometry.h"
#include "render/surface.h"
#include "shell/wallpaper.h"

namespace seventaskbar {

// Partie d'une fenêtre qui recouvre la zone demandée. Les pixels publiés ne changent
// plus : ils se lisent depuis un autre fil sans copie.
struct CapturedPart {
    HWND window = nullptr;
    Rect region;  // pixels d'écran
    std::shared_ptr<const std::vector<std::uint8_t>> pixels;  // BGRA prémultiplié
};

// Les appels à Windows, tous faits sur le fil de capture. Chacun peut être lent, ou
// ne jamais revenir.
class CaptureEngine {
public:
    CaptureEngine() = default;
    virtual ~CaptureEngine() = default;
    CaptureEngine(const CaptureEngine&) = delete;
    CaptureEngine& operator=(const CaptureEngine&) = delete;

    // Avant la première capture. Faux si la capture est impossible.
    virtual bool Prepare(const SharedGraphics& graphics) = 0;
    virtual bool Open(HWND window) = 0;
    // Dernière image de la fenêtre. Renvoie true si `part` a changé.
    virtual bool Grab(HWND window, const Rect& area, CapturedPart& part) = 0;
    virtual void Close(HWND window) = 0;
    // Plus aucune capture : rend le périphérique graphique.
    virtual void Release() = 0;
    virtual bool Exists(HWND window) const = 0;
};

// Images des fenêtres qui passent sous la barre. La capture vit sur son propre fil :
// le fil d'interface lui envoie ses demandes et lit la dernière image, sans jamais
// l'attendre. Si Windows ne répond plus, ce fil est abandonné et un autre le remplace.
// Les fonctions de cette classe sont réservées au fil d'interface.
class WindowCapturer {
public:
    using EngineFactory = std::function<std::unique_ptr<CaptureEngine>()>;
    using Report = std::function<void(std::wstring_view)>;
    struct Timing {
        // Fermeture d'une capture inutile ; aucun blocage relevé à partir de 100 ms
        // après la mort du programme.
        std::int64_t closeDelay = 500;
        // Au-delà, Windows ne répondra plus. L'ouverture d'une capture a déjà pris
        // 1,7 s sur une machine chargée.
        std::int64_t stallLimit = 5000;
        int restarts = 3;
    };

    // `report` : reçoit une ligne pour le journal quand Windows ne répond plus.
    WindowCapturer(EngineFactory factory, Report report);
    WindowCapturer(EngineFactory factory, Report report, const Timing& timing);
    ~WindowCapturer();
    WindowCapturer(const WindowCapturer&) = delete;
    WindowCapturer& operator=(const WindowCapturer&) = delete;

    // `windows` : les fenêtres qui recouvrent `area` (pixels d'écran), de la plus
    // haute à la plus basse. Demande leurs images et prend les dernières arrivées.
    // Renvoie true si le résultat a changé depuis le dernier appel.
    bool Update(const std::vector<HWND>& windows, const Rect& area,
                const SharedGraphics& graphics) noexcept;
    // Pose les fenêtres capturées, de la plus basse à la plus haute, sur `strip`
    // (déjà rempli du fond d'écran).
    void Compose(WallpaperStrip& strip) const;
    // Plus de fenêtre sous la barre : les captures se fermeront d'elles-mêmes.
    void Stop() noexcept;
    // Faux si Windows refuse la capture ou ne répond décidément plus.
    bool available() const noexcept { return available_; }

private:
    struct Shared;
    static void Run(std::shared_ptr<Shared> shared, EngineFactory factory,
                    std::int64_t closeDelay) noexcept;

    bool Start() noexcept;
    void Send(const std::vector<HWND>& windows, const Rect& area,
              const SharedGraphics& graphics);
    // Abandonne le fil s'il est bloqué. Renvoie false s'il n'y en a plus.
    bool CheckStall() noexcept;
    void Abandon() noexcept;

    EngineFactory factory_;
    Report report_;
    Timing timing_;
    StallWatch stall_;
    std::shared_ptr<Shared> shared_;  // partagé avec le fil, qui peut nous survivre
    std::thread thread_;
    bool available_ = true;
    bool gaveUp_ = false;
    std::uint64_t seen_ = 0;  // dernière version lue
    std::vector<HWND> order_;  // de la plus haute à la plus basse
    std::shared_ptr<const std::vector<CapturedPart>> parts_;
};

}  // namespace seventaskbar
