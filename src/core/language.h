#pragma once

#include <cwctype>
#include <string>
#include <string_view>

namespace seventaskbar {

// Abréviation affichée par le bouton de langue, comme sous Windows 7 : la
// langue d'un nom de paramètres régionaux, en majuscules (« fr-FR » donne
// « FR », « en-US » donne « EN », « quz-PE » donne « QUZ »). Vide si le nom ne
// commence pas par une langue de 2 ou 3 lettres.
inline std::wstring LanguageAbbreviation(std::wstring_view localeName) {
    std::wstring code;
    for (const wchar_t c : localeName) {
        if (c == L'-' || c == L'_') {
            break;
        }
        if (!std::iswalpha(c) || c > 0x7F) {
            return {};
        }
        code += static_cast<wchar_t>(std::towupper(c));
    }
    return code.size() == 2 || code.size() == 3 ? code : std::wstring{};
}

}  // namespace seventaskbar
