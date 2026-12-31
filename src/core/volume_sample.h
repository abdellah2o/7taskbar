#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

namespace seventaskbar {

// Son joué quand on a fini de régler le volume.
enum class VolumeSample {
    Ding,    // celui de Windows 7
    System,  // le son par défaut réglé dans Windows, qui peut être « aucun »
};

// `scheme` : fichier du son par défaut dans les réglages de Windows, vide si les sons
// sont coupés, nullopt s'il ne peut pas être lu. Seul le son d'origine de Windows 11 est
// remplacé : un son choisi par l'utilisateur, ou aucun, est respecté.
constexpr VolumeSample ChooseVolumeSample(std::optional<std::wstring_view> scheme) noexcept {
    constexpr std::wstring_view kWindows11 = L"windows background.wav";
    if (!scheme) {
        return VolumeSample::System;
    }
    const std::size_t folder = scheme->rfind(L'\\');
    const std::wstring_view file =
        folder == std::wstring_view::npos ? *scheme : scheme->substr(folder + 1);
    if (file.size() != kWindows11.size()) {
        return VolumeSample::System;
    }
    for (std::size_t i = 0; i < file.size(); ++i) {
        const wchar_t c = file[i];
        const wchar_t lower =
            c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + (L'a' - L'A')) : c;
        if (lower != kWindows11[i]) {
            return VolumeSample::System;
        }
    }
    return VolumeSample::Ding;
}

}  // namespace seventaskbar
