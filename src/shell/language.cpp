#include "shell/language.h"

#include <algorithm>
#include <iterator>

#include "core/language.h"

namespace seventaskbar {

InputLanguage DescribeLayout(HKL layout) {
    InputLanguage language;
    language.layout = layout;
    const auto id = static_cast<LANGID>(reinterpret_cast<UINT_PTR>(layout) & 0xFFFF);
    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = {};
    if (LCIDToLocaleName(MAKELCID(id, SORT_DEFAULT), locale, LOCALE_NAME_MAX_LENGTH, 0) == 0) {
        return language;
    }
    language.abbreviation = LanguageAbbreviation(locale);
    wchar_t name[128] = {};
    if (GetLocaleInfoEx(locale, LOCALE_SLOCALIZEDDISPLAYNAME, name,
                        static_cast<int>(std::size(name))) > 0) {
        language.name = name;
    } else {
        language.name = locale;
    }
    return language;
}

std::vector<InputLanguage> InputLanguages() {
    std::vector<InputLanguage> languages;
    const int count = GetKeyboardLayoutList(0, nullptr);
    if (count <= 0) {
        return languages;
    }
    std::vector<HKL> layouts(static_cast<std::size_t>(count));
    const int read = GetKeyboardLayoutList(count, layouts.data());
    layouts.resize(static_cast<std::size_t>(std::max(0, read)));
    for (const HKL layout : layouts) {
        languages.push_back(DescribeLayout(layout));
    }
    return languages;
}

HKL LayoutOf(HWND window) noexcept {
    const DWORD thread = window ? GetWindowThreadProcessId(window, nullptr) : 0;
    return GetKeyboardLayout(thread);
}

void RequestLayout(HWND window, HKL layout) noexcept {
    if (window && layout) {
        PostMessageW(window, WM_INPUTLANGCHANGEREQUEST, 0, reinterpret_cast<LPARAM>(layout));
    }
}

}  // namespace seventaskbar
