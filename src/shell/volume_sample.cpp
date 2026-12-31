#include "shell/volume_sample.h"

#include <windows.h>

#include <mmsystem.h>

#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include "core/volume_sample.h"

namespace seventaskbar {
namespace {

// Fichier du son par défaut (celui de MessageBeep), dans le modèle de sons en cours.
std::optional<std::wstring> SchemeSound() {
    wchar_t file[MAX_PATH] = {};
    DWORD bytes = sizeof(file);
    if (RegGetValueW(HKEY_CURRENT_USER, L"AppEvents\\Schemes\\Apps\\.Default\\.Default\\.Current",
                     nullptr, RRF_RT_REG_SZ, nullptr, file, &bytes) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    return std::wstring(file);
}

}  // namespace

void PlayVolumeSample() noexcept {
    try {
        const std::optional<std::wstring> scheme = SchemeSound();
        wchar_t windows[MAX_PATH] = {};
        const UINT length =
            GetSystemWindowsDirectoryW(windows, static_cast<UINT>(std::size(windows)));
        if (length > 0 && length < std::size(windows) &&
            ChooseVolumeSample(scheme ? std::optional<std::wstring_view>(*scheme)
                                      : std::nullopt) == VolumeSample::Ding) {
            const std::wstring ding = std::wstring(windows) + L"\\Media\\Windows Ding.wav";
            // Sans attente, PlaySound réussit même si le fichier n'existe pas (vérifié).
            if (GetFileAttributesW(ding.c_str()) != INVALID_FILE_ATTRIBUTES &&
                PlaySoundW(ding.c_str(), nullptr,
                           SND_FILENAME | SND_ASYNC | SND_NODEFAULT | SND_SYSTEM)) {
                return;
            }
        }
    } catch (...) {
    }
    MessageBeep(MB_OK);
}

}  // namespace seventaskbar
