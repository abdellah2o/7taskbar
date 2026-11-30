#pragma once

#include <windows.h>

#include <d3d11.h>
#include <windows.graphics.capture.h>
#include <wrl/client.h>

#include <cstdint>
#include <map>
#include <vector>

#include "core/geometry.h"
#include "shell/wallpaper.h"

namespace seventaskbar {

// Images des fenêtres qui passent sous la barre, par l'API de capture de
// fenêtres de Windows (Windows.Graphics.Capture) : une session par fenêtre, sans
// bordure de capture ni curseur. Seule la partie de chaque fenêtre qui recouvre
// la zone demandée est copiée en mémoire. Rien n'est enregistré ni envoyé. La
// barre n'a pas à être cachée des captures, contrairement à une capture d'écran.
// Réservé au fil d'interface.
class WindowCapturer {
public:
    WindowCapturer() = default;
    ~WindowCapturer();
    WindowCapturer(const WindowCapturer&) = delete;
    WindowCapturer& operator=(const WindowCapturer&) = delete;

    // `windows` : les fenêtres qui recouvrent `area` (pixels d'écran), de la plus
    // haute à la plus basse. Ouvre et ferme les sessions, récupère les nouvelles
    // images. Renvoie true si une image a changé depuis le dernier appel.
    bool Update(const std::vector<HWND>& windows, const Rect& area) noexcept;
    // Pose les fenêtres capturées, de la plus basse à la plus haute, sur `strip`
    // (déjà rempli du fond d'écran).
    void Compose(WallpaperStrip& strip) const;
    // Ferme toutes les sessions.
    void Stop() noexcept;
    // Les sessions ont pu démarrer (API disponible). Faux tant qu'aucun appel.
    bool available() const noexcept { return available_; }

private:
    struct Capture {
        Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem> item;
        Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IDirect3D11CaptureFramePool>
            pool;
        Microsoft::WRL::ComPtr<ABI::Windows::Graphics::Capture::IGraphicsCaptureSession>
            session;
        ABI::Windows::Graphics::SizeInt32 size{};     // taille des tampons
        ABI::Windows::Graphics::SizeInt32 content{};  // taille de la dernière image
        // Copie de la dernière image : sert aussi quand la fenêtre bouge sans
        // produire d'image nouvelle.
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        UINT textureWidth = 0;
        UINT textureHeight = 0;
        Rect region;  // partie copiée, en pixels d'écran
        Rect copied;  // zone de la dernière copie
        std::vector<std::uint8_t> pixels;  // BGRA prémultiplié, ligne après ligne
    };

    bool Initialize() noexcept;
    bool Open(HWND window, Capture& capture) noexcept;
    static void Close(Capture& capture) noexcept;
    // Récupère la dernière image de la fenêtre ; true si elle a changé.
    bool Grab(HWND window, Capture& capture, const Rect& area) noexcept;

    Microsoft::WRL::ComPtr<ID3D11Device> d3d_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> immediate_;
    Microsoft::WRL::ComPtr<ABI::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice>
        device_;
    bool initialized_ = false;
    bool available_ = false;
    std::map<HWND, Capture> captures_;
    std::vector<HWND> order_;  // de la plus haute à la plus basse
};

}  // namespace seventaskbar
