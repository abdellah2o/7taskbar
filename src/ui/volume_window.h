#pragma once

#include <functional>

#include "render/volume_paint.h"
#include "shell/volume_control.h"
#include "ui/panel_window.h"

namespace seventaskbar {

// Fenêtre du volume façon Windows 7 : appareil, curseur avec le niveau du son, coupure et
// lien vers le mélangeur.
class VolumeWindow final : public PanelWindow {
public:
    // Appelé quand le volume ou la coupure change, pour l'indicateur de la barre.
    using ChangeHandler = std::function<void(int volume, bool muted)>;

    bool Create(HINSTANCE instance, ChangeHandler handler) noexcept;

protected:
    const wchar_t* ClassName() const noexcept override;
    Size DipSize() const noexcept override { return kVolumePanelDip; }
    bool OnOpen() noexcept override;
    void OnClose() noexcept override;
    void Paint(ID2D1DeviceContext* context, const AeroPanelStyle& style,
               PanelText& text) override;
    void OnMouse(UINT message, double x, double y) noexcept override;
    void OnMouseLeave() noexcept override;
    void OnKey(WPARAM key) noexcept override;
    void OnKeyUp() noexcept override;
    void OnWheel(int delta) noexcept override;
    void OnTimer(UINT_PTR id) noexcept override;
    bool OverLink() const noexcept override { return hover_ == VolumePart::Mixer; }

private:
    void Point(double x, double y) noexcept;
    // Relit le volume ; redessine s'il a changé.
    void Refresh() noexcept;
    // Une autre sortie est prise (casque branché ou débranché, fenêtre ouverte).
    void OnOutputSwitched() noexcept;
    void SetVolume(int volume) noexcept;
    // Comme Windows 7 : un son au nouveau volume, une fois le réglage fini.
    void PlaySample() noexcept;
    void PageTowards(double y) noexcept;
    void Press(double x, double y) noexcept;
    void Release(double x, double y) noexcept;
    void ShowBubble() noexcept;
    void UpdateTips() noexcept;

    ChangeHandler handler_;
    VolumeControl control_;
    VolumeControl::State state_;
    LayerWindow bubble_;
    PanelText bubbleText_;
    VolumePart hover_ = VolumePart::None;
    VolumePart pressed_ = VolumePart::None;
    bool onThumb_ = false;
    bool dragging_ = false;
    double grab_ = 0.0;   // écart entre la souris et le milieu du curseur
    double pageTo_ = 0.0;  // hauteur visée par un clic maintenu sur la glissière
    int wheel_ = 0;       // fraction de cran en attente
    int sinceCheck_ = 0;  // relectures depuis le dernier contrôle de la sortie
    int unread_ = 0;      // relectures manquées d'affilée
    bool changed_ = false;  // volume réglé depuis le dernier son
};

}  // namespace seventaskbar
