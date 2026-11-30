#pragma once

#include <windows.h>

#include <shobjidl.h>
#include <wrl/client.h>

#include <vector>

namespace seventaskbar {

// Liste les fenêtres qui doivent avoir un bouton. COM doit être initialisé.
class WindowEnumerator {
public:
    WindowEnumerator() noexcept;

    // De la plus en arrière à la plus en avant.
    std::vector<HWND> TaskbarWindows() const;

private:
    bool IsEligible(HWND window) const noexcept;

    Microsoft::WRL::ComPtr<IVirtualDesktopManager> desktops_;
};

// Bouton correspondant à la fenêtre au premier plan : elle-même ou, pour un
// dialogue, l'un de ses propriétaires. nullptr si aucun.
HWND ActiveTaskWindow(HWND foreground, const std::vector<HWND>& tasks) noexcept;

}  // namespace seventaskbar
