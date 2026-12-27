#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>

// Message que shell32 envoie à la fenêtre Shell_TrayWnd pour SHAppBarMessage
// (WM_COPYDATA, dwData = 0). Format NON DOCUMENTÉ, relevé sur Windows 11 build
// 26300 (voir docs/tray-research.md), identique en 32 et 64 bits : 64 octets,
//   +0 taille d'APPBARDATA (40), +40 message ABM_*, +56 processus appelant.
// La valeur rendue par la fenêtre est celle que reçoit l'appelant.
namespace seventaskbar {

inline constexpr std::size_t kAppBarMessageBytes = 64;
inline constexpr std::uint32_t kAppBarDataBytes = 40;

struct AppBarRequest {
    std::uint32_t message = 0;
    std::uint32_t process = 0;
};

inline std::optional<AppBarRequest> ParseAppBarRequest(
    std::span<const std::byte> data) noexcept {
    if (data.size() != kAppBarMessageBytes) {
        return std::nullopt;
    }
    const auto read32 = [&data](std::size_t offset) {
        std::uint32_t value = 0;
        std::memcpy(&value, data.data() + offset, sizeof(value));
        return value;
    };
    if (read32(0) != kAppBarDataBytes) {
        return std::nullopt;
    }
    return AppBarRequest{read32(40), read32(56)};
}

// Réponse à donner à une application, d'après celle de Windows. La barre native
// est en masquage automatique parce que 7taskbar la cache : elle ne peut pas
// surgir au bord de l'écran. Les applications fondées sur Chromium (VS Code,
// Chrome, Discord...) laisseraient sinon 2 px vides pour elle en bas de leurs
// fenêtres agrandies. `ownerIsNative` : la fenêtre rendue par Windows est une de
// ses barres, et non celle d'un autre programme.
constexpr std::intptr_t HideNativeAutoHide(std::uint32_t message, std::intptr_t result,
                                           bool ownerIsNative) noexcept {
    constexpr std::uint32_t kGetState = 0x4;          // ABM_GETSTATE
    constexpr std::uint32_t kGetAutoHideBar = 0x7;    // ABM_GETAUTOHIDEBAR
    constexpr std::uint32_t kGetAutoHideBarEx = 0xB;  // ABM_GETAUTOHIDEBAREX
    constexpr std::intptr_t kAutoHide = 0x1;          // ABS_AUTOHIDE
    if (message == kGetState) {
        return result & ~kAutoHide;
    }
    if ((message == kGetAutoHideBar || message == kGetAutoHideBarEx) && ownerIsNative) {
        return 0;
    }
    return result;
}

// Une fenêtre agrandie dont le contenu s'arrête juste 2 px au-dessus du bas de la
// zone de travail a gardé la place d'une barre masquée (Chromium :
// kAutoHideTaskbarThicknessPx, en pixels quelle que soit l'échelle).
constexpr bool KeepsAutoHideGap(int clientBottom, int workBottom) noexcept {
    return workBottom - clientBottom == 2;
}

}  // namespace seventaskbar
