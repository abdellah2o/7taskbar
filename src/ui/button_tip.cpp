#include "ui/button_tip.h"

#include <commctrl.h>

#include <algorithm>

#include "core/geometry.h"

namespace seventaskbar {
namespace {

constexpr UINT_PTR kTipTimerId = 1;
constexpr UINT kTipDelayMs = 500;
constexpr int kTipGapDip = 4;  // entre l'infobulle et la barre
constexpr wchar_t kSelfProperty[] = L"7taskbar.ButtonTip";

TTTOOLINFOW Tool(HWND owner, wchar_t* text) noexcept {
    TTTOOLINFOW tool{};
    tool.cbSize = TTTOOLINFOW_V2_SIZE;
    tool.uFlags = TTF_TRACK | TTF_ABSOLUTE;
    tool.hwnd = owner;
    tool.uId = 1;
    tool.lpszText = text;
    return tool;
}

}  // namespace

ButtonTip::~ButtonTip() {
    if (tooltip_) {
        KillTimer(tooltip_, kTipTimerId);
        RemovePropW(tooltip_, kSelfProperty);
        DestroyWindow(tooltip_);
    }
}

bool ButtonTip::Create(HINSTANCE instance, HWND owner) noexcept {
    owner_ = owner;
    tooltip_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, TOOLTIPS_CLASSW, nullptr,
                               WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0, owner,
                               nullptr, instance, nullptr);
    if (!tooltip_) {
        return false;
    }
    SetPropW(tooltip_, kSelfProperty, this);
    SendMessageW(tooltip_, TTM_SETMAXTIPWIDTH, 0, 600);
    wchar_t empty[] = L"";
    TTTOOLINFOW tool = Tool(owner_, empty);
    SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    return true;
}

void ButtonTip::Point(std::uint64_t key, const std::wstring& text, const RECT& button,
                      int barTop) noexcept {
    if (!tooltip_) {
        return;
    }
    if (key == key_ && key != 0) {
        return;
    }
    Hide();
    if (key == 0 || text.empty()) {
        return;
    }
    try {
        text_ = text;
    } catch (...) {
        return;
    }
    key_ = key;
    button_ = button;
    barTop_ = barTop;
    SetTimer(tooltip_, kTipTimerId, kTipDelayMs, &ButtonTip::OnTimer);
}

void ButtonTip::Hide() noexcept {
    key_ = 0;
    if (!tooltip_) {
        return;
    }
    KillTimer(tooltip_, kTipTimerId);
    if (shown_) {
        shown_ = false;
        TTTOOLINFOW tool = Tool(owner_, nullptr);
        SendMessageW(tooltip_, TTM_TRACKACTIVATE, FALSE, reinterpret_cast<LPARAM>(&tool));
    }
}

void CALLBACK ButtonTip::OnTimer(HWND window, UINT, UINT_PTR, DWORD) noexcept {
    KillTimer(window, kTipTimerId);
    if (auto* self = static_cast<ButtonTip*>(GetPropW(window, kSelfProperty))) {
        self->Show();
    }
}

void ButtonTip::Show() noexcept {
    if (key_ == 0) {
        return;
    }
    TTTOOLINFOW tool = Tool(owner_, text_.data());
    SendMessageW(tooltip_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&tool));
    // Affichée d'abord à l'écart, puis placée d'après sa taille réelle : celle
    // annoncée par TTM_GETBUBBLESIZE ne correspondait pas (essai du 01/12/2026,
    // infobulle à cheval sur la barre).
    SendMessageW(tooltip_, TTM_TRACKPOSITION, 0, MAKELPARAM(button_.left, 0));
    SendMessageW(tooltip_, TTM_TRACKACTIVATE, TRUE, reinterpret_cast<LPARAM>(&tool));
    RECT bubble{};
    GetWindowRect(tooltip_, &bubble);
    const int width = bubble.right - bubble.left;
    const int height = bubble.bottom - bubble.top;
    // Centrée au-dessus du bouton, sans sortir de l'écran.
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromRect(&button_, MONITOR_DEFAULTTONEAREST), &monitor);
    const int dpi = static_cast<int>(GetDpiForWindow(owner_));
    const int center = (button_.left + button_.right) / 2;
    const int x = std::clamp(center - width / 2, static_cast<int>(monitor.rcMonitor.left),
                             std::max(static_cast<int>(monitor.rcMonitor.left),
                                      static_cast<int>(monitor.rcMonitor.right) - width));
    const int y = std::max(static_cast<int>(monitor.rcMonitor.top),
                           barTop_ - ScaleDip(kTipGapDip, dpi > 0 ? dpi : 96) - height);
    SendMessageW(tooltip_, TTM_TRACKPOSITION, 0, MAKELPARAM(x, y));
    // Au-dessus de la barre, elle-même au premier plan permanent ; position
    // imposée aussi ici, au cas où l'infobulle corrigerait la sienne.
    SetWindowPos(tooltip_, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    shown_ = true;
}

}  // namespace seventaskbar
