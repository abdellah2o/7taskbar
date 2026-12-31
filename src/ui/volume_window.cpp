#include "ui/volume_window.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "app_ids.h"
#include "shell/system_tools.h"
#include "shell/volume_sample.h"

namespace seventaskbar {
namespace {

constexpr UINT_PTR kRefreshTimerId = 1;
constexpr UINT_PTR kPageTimerId = 2;
constexpr UINT kRefreshMs = 33;  // niveau du son : 30 images par seconde
constexpr int kChecksEvery = 8;  // relectures entre deux contrôles de la sortie par défaut
// Changement de sortie : Windows peut n'en avoir aucune un court instant.
constexpr int kUnreadLimit = 30;
constexpr UINT kPageDelayMs = 350;
constexpr UINT kPageRepeatMs = 90;
constexpr UINT kTipDevice = 1;
constexpr UINT kTipMute = 2;
constexpr float kPeakStep = 114.0f;  // hauteur du niveau, en unités

}  // namespace

bool VolumeWindow::Create(HINSTANCE instance, ChangeHandler handler) noexcept {
    try {
        handler_ = std::move(handler);
    } catch (...) {
        return false;
    }
    return PanelWindow::Create(instance) && bubble_.Create(instance);
}

const wchar_t* VolumeWindow::ClassName() const noexcept { return kVolumeWindowClass; }

bool VolumeWindow::OnOpen() noexcept {
    hover_ = pressed_ = VolumePart::None;
    onThumb_ = dragging_ = false;
    wheel_ = 0;
    sinceCheck_ = unread_ = 0;
    changed_ = false;
    // La sortie par défaut a pu changer depuis la dernière ouverture.
    if (!control_.Open() || !control_.Read(state_)) {
        control_.Close();
        return false;
    }
    UpdateTips();
    SetTimer(window(), kRefreshTimerId, kRefreshMs, nullptr);
    return true;
}

void VolumeWindow::OnClose() noexcept {
    KillTimer(window(), kRefreshTimerId);
    KillTimer(window(), kPageTimerId);
    bubble_.Hide();
    control_.Close();
}

void VolumeWindow::Paint(ID2D1DeviceContext* context, const AeroPanelStyle& style,
                         PanelText& text) {
    VolumeVisual visual;
    visual.style = style;
    visual.volume = state_.volume;
    visual.peak = state_.peak;
    visual.muted = state_.muted;
    visual.dragging = dragging_;
    visual.onThumb = onThumb_;
    visual.hover = hover_;
    visual.pressed = pressed_;
    visual.mixer = L"Mélangeur";
    PaintVolumePanel(context, visual, text);
}

void VolumeWindow::UpdateTips() noexcept {
    try {
        SetTip(kTipDevice, kVolumeDeviceDip, control_.name());
        SetTip(kTipMute, kVolumeMuteDip, state_.muted ? L"Rétablir le son" : L"Couper le son");
    } catch (...) {
    }
}

void VolumeWindow::Refresh() noexcept {
    VolumeControl::State state;
    bool read = control_.Read(state);
    if (!read || ++sinceCheck_ >= kChecksEvery) {
        sinceCheck_ = 0;
        if (control_.Follow() == VolumeControl::Output::Switched) {
            OnOutputSwitched();
            read = control_.Read(state);
        }
    }
    if (!read) {
        if (++unread_ >= kUnreadLimit) {
            Hide();  // plus aucune sortie
        }
        return;
    }
    unread_ = 0;
    state.peak = std::round(state.peak * kPeakStep) / kPeakStep;
    if (state == state_) {
        return;
    }
    const VolumeControl::State before = std::exchange(state_, state);
    if (before.muted != state.muted) {
        UpdateTips();
    }
    if (handler_ && (before.muted != state.muted || before.volume != state.volume)) {
        try {
            handler_(state.volume, state.muted);
        } catch (...) {
        }
    }
    Redraw();
}

void VolumeWindow::OnOutputSwitched() noexcept {
    // Un réglage en cours visait l'autre appareil : poursuivi, il porterait d'un coup le
    // casque au volume des haut-parleurs.
    KillTimer(window(), kPageTimerId);
    pressed_ = VolumePart::None;
    dragging_ = false;
    wheel_ = 0;
    changed_ = false;
    bubble_.Hide();
    if (GetCapture() == window()) {
        ReleaseCapture();
    }
    UpdateTips();
    Redraw();
}

void VolumeWindow::SetVolume(int volume) noexcept {
    const int wanted = std::clamp(volume, 0, 100);
    if (wanted != state_.volume) {
        control_.SetVolume(wanted);
        // Relevé sous Windows 7 : régler le volume rétablit le son coupé.
        if (state_.muted) {
            control_.SetMuted(false);
        }
        changed_ = true;
    }
    Refresh();
}

void VolumeWindow::PlaySample() noexcept {
    if (std::exchange(changed_, false)) {
        PlayVolumeSample();
    }
}

void VolumeWindow::Point(double x, double y) noexcept {
    const VolumePart part = VolumePartAt(x, y);
    const bool onThumb = OnVolumeThumb(x, y, state_.volume);
    if (part != hover_ || onThumb != onThumb_) {
        hover_ = part;
        onThumb_ = onThumb;
        Redraw();
    }
}

void VolumeWindow::ShowBubble() noexcept {
    const double unit = static_cast<double>(dpi()) / kBaseDpi;
    const int width = VolumeBubbleWidthDip(state_.volume);
    const auto pixels = [unit](double dip) { return static_cast<int>(std::lround(dip * unit)); };
    const int left = frame().left + pixels(27.0 - width);
    const int top = frame().top + pixels(std::round(VolumeY(state_.volume)) - 10.0);
    bubble_.Show({left, top, left + pixels(width + kVolumeBubbleShadowDip),
                  top + pixels(kVolumeBubbleHeightDip + kVolumeBubbleShadowDip)},
                 nullptr, [this](ID2D1DeviceContext* context) {
                     PaintVolumeBubble(context, state_.volume, dpi(), bubbleText_);
                 });
}

// Un clic sur la glissière rapproche le curseur d'une page, sans dépasser la souris.
void VolumeWindow::PageTowards(double y) noexcept {
    const double middle = VolumeY(state_.volume);
    if (std::abs(y - middle) <= kVolumeThumbHalfDip) {
        KillTimer(window(), kPageTimerId);
        return;
    }
    SetVolume(state_.volume + (y < middle ? kVolumePage : -kVolumePage));
}

void VolumeWindow::Press(double x, double y) noexcept {
    Point(x, y);
    pressed_ = hover_;
    if (pressed_ == VolumePart::None) {
        return;
    }
    SetCapture(window());
    if (pressed_ == VolumePart::Slider) {
        if (onThumb_) {
            dragging_ = true;
            grab_ = y - VolumeY(state_.volume);
            ShowBubble();
        } else {
            pageTo_ = y;
            SetTimer(window(), kPageTimerId, kPageDelayMs, nullptr);
            PageTowards(y);  // peut arrêter ce minuteur
        }
    }
    Redraw();
}

void VolumeWindow::Release(double x, double y) noexcept {
    const VolumePart pressed = std::exchange(pressed_, VolumePart::None);
    KillTimer(window(), kPageTimerId);
    if (GetCapture() == window()) {
        ReleaseCapture();
    }
    if (std::exchange(dragging_, false)) {
        bubble_.Hide();
    }
    Point(x, y);
    Redraw();
    if (pressed == VolumePart::Slider) {
        PlaySample();
        return;
    }
    if (pressed == VolumePart::None || pressed != hover_) {
        return;  // relâché ailleurs
    }
    switch (pressed) {
        case VolumePart::Mute:
            control_.SetMuted(!state_.muted);
            Refresh();
            break;
        case VolumePart::Device:
            Hide();
            OpenControlPanel(L"mmsys.cpl,,0");
            break;
        case VolumePart::Mixer:
            Hide();
            OpenSystemTool(L"sndvol.exe");
            break;
        default:
            break;
    }
}

void VolumeWindow::OnMouse(UINT message, double x, double y) noexcept {
    switch (message) {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            Press(x, y);
            break;
        case WM_LBUTTONUP:
            Release(x, y);
            break;
        default:
            if (dragging_) {
                SetVolume(VolumeAt(y - grab_));
                if (dragging_) {  // sauf si la sortie vient de changer
                    ShowBubble();
                }
            } else {
                Point(x, y);
            }
            break;
    }
}

void VolumeWindow::OnMouseLeave() noexcept {
    if (!dragging_ && (hover_ != VolumePart::None || onThumb_)) {
        hover_ = VolumePart::None;
        onThumb_ = false;
        Redraw();
    }
}

void VolumeWindow::OnKey(WPARAM key) noexcept {
    switch (key) {
        case VK_UP:
        case VK_RIGHT:
            SetVolume(state_.volume + kVolumeLine);
            break;
        case VK_DOWN:
        case VK_LEFT:
            SetVolume(state_.volume - kVolumeLine);
            break;
        case VK_PRIOR:
            SetVolume(state_.volume + kVolumePage);
            break;
        case VK_NEXT:
            SetVolume(state_.volume - kVolumePage);
            break;
        case VK_HOME:
            SetVolume(100);
            break;
        case VK_END:
            SetVolume(0);
            break;
        default:
            break;
    }
}

void VolumeWindow::OnKeyUp() noexcept { PlaySample(); }

void VolumeWindow::OnWheel(int delta) noexcept {
    wheel_ += delta;
    const int notches = wheel_ / WHEEL_DELTA;
    wheel_ -= notches * WHEEL_DELTA;
    if (notches != 0) {
        SetVolume(state_.volume + notches * kVolumeWheel);
    }
}

void VolumeWindow::OnTimer(UINT_PTR id) noexcept {
    if (id == kRefreshTimerId) {
        Refresh();
    } else if (id == kPageTimerId) {
        SetTimer(window(), kPageTimerId, kPageRepeatMs, nullptr);
        PageTowards(pageTo_);
    }
}

}  // namespace seventaskbar
