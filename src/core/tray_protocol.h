#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>

// Message que shell32 envoie à la fenêtre Shell_TrayWnd pour Shell_NotifyIcon
// (WM_COPYDATA, dwData = 1). Format NON DOCUMENTÉ, relevé sur Windows 11 build
// 26300 (voir docs/tray-research.md). Il est identique pour les applications 32
// et 64 bits : les handles y sont sur 32 bits.
//
//   u32 signature, u32 opération, NOTIFYICONDATAW 32 bits (956 octets),
//   puis le chemin de l'appelant (non utilisé).
namespace seventaskbar {

inline constexpr std::uint32_t kTraySignature = 0x34753423u;
inline constexpr std::size_t kTrayHeaderBytes = 8;
inline constexpr std::size_t kTrayIconDataBytes = 956;
inline constexpr std::size_t kTrayTipChars = 128;  // infobulle, zéro final compris

enum class TrayOperation : std::uint32_t {
    Add = 0,
    Modify = 1,
    Delete = 2,
    SetFocus = 3,
    SetVersion = 4,
};

// Valeurs NIF_* et NIS_* de shellapi.h.
inline constexpr std::uint32_t kTrayHasMessage = 0x01;
inline constexpr std::uint32_t kTrayHasIcon = 0x02;
inline constexpr std::uint32_t kTrayHasTip = 0x04;
inline constexpr std::uint32_t kTrayHasState = 0x08;
inline constexpr std::uint32_t kTrayHasGuid = 0x20;
inline constexpr std::uint32_t kTrayStateHidden = 0x01;

// Numéro de message par lequel une application peut demander à être prévenue des
// clics : de WM_USER à 0xFFFF. En dessous, ce sont les messages de Windows
// (fermeture d'une fenêtre, commande de menu...), qu'un clic ne doit pas envoyer.
constexpr bool IsTrayCallback(std::uint32_t callback) noexcept {
    return callback >= 0x0400u && callback <= 0xFFFFu;
}

struct TrayMessage {
    TrayOperation operation = TrayOperation::Add;
    std::uint32_t window = 0;
    std::uint32_t id = 0;
    std::uint32_t flags = 0;
    std::uint32_t callback = 0;
    std::uint32_t icon = 0;
    std::wstring tip;
    std::uint32_t state = 0;
    std::uint32_t stateMask = 0;
    std::uint32_t version = 0;  // pour SetVersion
    std::array<std::uint8_t, 16> guid{};
};

inline std::optional<TrayMessage> ParseTrayMessage(std::span<const std::byte> data) {
    static_assert(sizeof(wchar_t) == 2);
    if (data.size() < kTrayHeaderBytes + kTrayIconDataBytes) {
        return std::nullopt;
    }
    const auto read32 = [&data](std::size_t offset) {
        std::uint32_t value = 0;
        std::memcpy(&value, data.data() + offset, sizeof(value));
        return value;
    };
    if (read32(0) != kTraySignature || read32(4) > 4) {
        return std::nullopt;
    }
    constexpr std::size_t base = kTrayHeaderBytes;
    // Positions dans NOTIFYICONDATAW 32 bits.
    constexpr std::size_t kTip = 24;
    constexpr std::size_t kState = 280;
    constexpr std::size_t kVersion = 800;
    constexpr std::size_t kGuid = 936;

    TrayMessage message;
    message.operation = static_cast<TrayOperation>(read32(4));
    message.window = read32(base + 4);
    message.id = read32(base + 8);
    message.flags = read32(base + 12);
    message.callback = read32(base + 16);
    message.icon = read32(base + 20);
    for (std::size_t i = 0; i < kTrayTipChars; ++i) {
        wchar_t c = 0;
        std::memcpy(&c, data.data() + base + kTip + i * 2, sizeof(c));
        if (c == L'\0') {
            break;
        }
        message.tip += c;
    }
    message.state = read32(base + kState);
    message.stateMask = read32(base + kState + 4);
    message.version = read32(base + kVersion);
    std::memcpy(message.guid.data(), data.data() + base + kGuid, message.guid.size());
    return message;
}

}  // namespace seventaskbar
