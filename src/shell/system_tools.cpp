#include "shell/system_tools.h"

#include <windows.h>

#include <shellapi.h>

#include <iterator>
#include <string>

namespace seventaskbar {

void OpenSystemTool(const wchar_t* program, const wchar_t* arguments) noexcept {
    wchar_t folder[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(folder, static_cast<UINT>(std::size(folder)));
    if (length == 0 || length >= std::size(folder)) {
        return;
    }
    try {
        const std::wstring path = std::wstring(folder) + L"\\" + program;
        ShellExecuteW(nullptr, L"open", path.c_str(), arguments, folder, SW_SHOWNORMAL);
    } catch (...) {
    }
}

void OpenControlPanel(const wchar_t* page) noexcept { OpenSystemTool(L"control.exe", page); }

}  // namespace seventaskbar
