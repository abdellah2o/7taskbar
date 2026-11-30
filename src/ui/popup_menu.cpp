#include "ui/popup_menu.h"

#include <memory>
#include <type_traits>

namespace seventaskbar {
namespace {

constexpr std::size_t kMaxLabel = 60;

struct MenuDestroyer {
    void operator()(HMENU menu) const noexcept { DestroyMenu(menu); }
};

}  // namespace

std::wstring MenuLabel(std::wstring_view text) {
    std::wstring label;
    for (const wchar_t c : text.substr(0, kMaxLabel)) {
        label += c == L'\t' || c == L'\n' || c == L'\r' ? L' ' : c;
        if (c == L'&') {
            label += L'&';
        }
    }
    if (text.size() > kMaxLabel) {
        label += L"…";
    }
    return label;
}

UINT ShowPopupMenu(HWND owner, POINT anchor, const std::vector<MenuItem>& items) noexcept {
    const std::unique_ptr<std::remove_pointer_t<HMENU>, MenuDestroyer> menu(CreatePopupMenu());
    if (!menu) {
        return 0;
    }
    for (const MenuItem& item : items) {
        const UINT flags = item.id == 0 ? MF_SEPARATOR
                                        : MF_STRING | (item.checked ? MF_CHECKED : 0u);
        AppendMenuW(menu.get(), flags, item.id, item.text.c_str());
    }
    const HWND previous = GetForegroundWindow();
    // Nécessaire pour que le menu se ferme en cliquant ailleurs.
    SetForegroundWindow(owner);
    const int choice = TrackPopupMenu(menu.get(), TPM_RETURNCMD | TPM_BOTTOMALIGN, anchor.x,
                                      anchor.y, 0, owner, nullptr);
    PostMessageW(owner, WM_NULL, 0, 0);
    if (choice == 0 && previous && GetForegroundWindow() == owner) {
        SetForegroundWindow(previous);
    }
    return static_cast<UINT>(choice);
}

}  // namespace seventaskbar
