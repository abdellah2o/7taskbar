#pragma once

#include <array>
#include <cstdint>
#include <cwctype>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace seventaskbar {

using GuidBytes = std::array<std::uint8_t, 16>;

// Réglage de Windows 11 pour une icône de notification, lu dans
// HKCU\Control Panel\NotifyIconSettings\<n> (non documenté) : programme,
// identifiant de l'icône (UID, ou GUID pour les icônes qui en ont un) et
// IsPromoted (1 : affichée dans la barre ; 0 ou absent : derrière la flèche).
struct NotifySetting {
    std::wstring path;  // chemin complet, dossiers connus déjà remplacés
    std::optional<std::uint32_t> uid;
    std::optional<GuidBytes> guid;
    bool promoted = false;
};

// « {7820AE81-23E3-4229-82C1-E41CB67D5B9C} » vers les octets d'une structure GUID
// en mémoire (trois premiers champs en petit-boutiste), comme dans les messages
// des icônes. nullopt si le texte n'a pas ce format.
inline std::optional<GuidBytes> ParseGuidBytes(std::wstring_view text) {
    if (text.size() != 38 || text.front() != L'{' || text.back() != L'}') {
        return std::nullopt;
    }
    const auto hex = [](wchar_t c) -> int {
        if (c >= L'0' && c <= L'9') {
            return c - L'0';
        }
        c = static_cast<wchar_t>(std::towlower(c));
        return c >= L'a' && c <= L'f' ? c - L'a' + 10 : -1;
    };
    // Position du premier chiffre de chaque octet, dans l'ordre d'écriture.
    constexpr int kDigits[16] = {1, 3, 5, 7, 10, 12, 15, 17, 20, 22, 25, 27, 29, 31, 33, 35};
    for (const int dash : {9, 14, 19, 24}) {
        if (text[static_cast<std::size_t>(dash)] != L'-') {
            return std::nullopt;
        }
    }
    std::uint8_t written[16] = {};
    for (int i = 0; i < 16; ++i) {
        const int high = hex(text[static_cast<std::size_t>(kDigits[i])]);
        const int low = hex(text[static_cast<std::size_t>(kDigits[i] + 1)]);
        if (high < 0 || low < 0) {
            return std::nullopt;
        }
        written[i] = static_cast<std::uint8_t>(high * 16 + low);
    }
    // Data1 (4 octets), Data2 et Data3 (2 octets) sont stockés à l'envers.
    return GuidBytes{written[3], written[2], written[1], written[0], written[5], written[4],
                     written[7], written[6], written[8], written[9], written[10],
                     written[11], written[12], written[13], written[14], written[15]};
}

inline bool SamePathNoCase(std::wstring_view a, std::wstring_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        wchar_t x = static_cast<wchar_t>(std::towlower(a[i]));
        wchar_t y = static_cast<wchar_t>(std::towlower(b[i]));
        x = x == L'/' ? L'\\' : x;
        y = y == L'/' ? L'\\' : y;
        if (x != y) {
            return false;
        }
    }
    return true;
}

// Windows affiche-t-il cette icône dans la barre ? Cherche les réglages du même
// programme et du même identifiant : le GUID si l'icône en a un, sinon l'UID.
// Une icône sans réglage connu est considérée comme masquée (c'est le choix par
// défaut de Windows 11 pour une nouvelle icône).
inline bool IsPromotedIcon(const std::vector<NotifySetting>& settings, std::wstring_view path,
                           std::uint32_t uid, const GuidBytes* guid) {
    for (const NotifySetting& setting : settings) {
        if (!setting.promoted || !SamePathNoCase(setting.path, path)) {
            continue;
        }
        if (guid ? setting.guid && *setting.guid == *guid : setting.uid && *setting.uid == uid) {
            return true;
        }
    }
    return false;
}

}  // namespace seventaskbar
