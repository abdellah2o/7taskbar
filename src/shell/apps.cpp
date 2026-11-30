#include "shell/apps.h"

#include <propkey.h>
#include <propsys.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <system_error>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr wchar_t kAppsFolder[] = L"shell:AppsFolder\\";

struct CoTaskMemFreer {
    void operator()(wchar_t* memory) const noexcept { CoTaskMemFree(memory); }
};
using CoString = std::unique_ptr<wchar_t, CoTaskMemFreer>;

std::wstring ExpandEnvironment(const std::wstring& text) {
    wchar_t buffer[2048];
    const DWORD length = ExpandEnvironmentStringsW(text.c_str(), buffer,
                                                   static_cast<DWORD>(std::size(buffer)));
    return length > 0 && length <= std::size(buffer) ? std::wstring(buffer) : text;
}

bool FileExists(const std::wstring& path) noexcept {
    return !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::wstring ShellDisplayName(const std::wstring& parsingName) {
    ComPtr<IShellItem2> item;
    if (FAILED(SHCreateItemFromParsingName(parsingName.c_str(), nullptr,
                                           IID_PPV_ARGS(&item)))) {
        return {};
    }
    // Le nom de produit d'un exécutable est plus parlant que son nom de fichier.
    PWSTR raw = nullptr;
    if (SUCCEEDED(item->GetString(PKEY_FileDescription, &raw))) {
        const CoString text(raw);
        if (text && *text.get()) {
            return text.get();
        }
    }
    raw = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &raw))) {
        const CoString text(raw);
        return text.get();
    }
    return {};
}

std::wstring StoreString(IPropertyStore* store, const PROPERTYKEY& key) {
    PROPVARIANT value;
    PropVariantInit(&value);
    std::wstring result;
    if (SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_LPWSTR && value.pwszVal) {
        result = value.pwszVal;
    }
    PropVariantClear(&value);
    return result;
}

Pin ReadShortcut(const std::filesystem::path& path) {
    Pin pin;
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link))) ||
        FAILED(link.As(&file)) || FAILED(file->Load(path.c_str(), STGM_READ))) {
        return pin;
    }
    wchar_t buffer[2048] = {};
    if (SUCCEEDED(link->GetPath(buffer, static_cast<int>(std::size(buffer)), nullptr,
                                SLGP_RAWPATH))) {
        pin.target = ExpandEnvironment(buffer);
    }
    buffer[0] = L'\0';
    if (SUCCEEDED(link->GetArguments(buffer, static_cast<int>(std::size(buffer))))) {
        pin.arguments = buffer;
    }
    ComPtr<IPropertyStore> store;
    if (SUCCEEDED(link.As(&store))) {
        pin.appUserModelId = StoreString(store.Get(), PKEY_AppUserModel_ID);
    }
    pin.name = path.stem().wstring();
    pin.shortcut = path.wstring();
    return pin;
}

}  // namespace

Pin PinFromWindow(const WindowIdentity& identity) {
    Pin pin;
    pin.appUserModelId = identity.appUserModelId;
    if (!identity.relaunchCommand.empty()) {
        // La fenêtre indique elle-même comment la relancer.
        int count = 0;
        const std::unique_ptr<LPWSTR[], decltype(&LocalFree)> parts(
            CommandLineToArgvW(identity.relaunchCommand.c_str(), &count), &LocalFree);
        if (parts && count > 0) {
            pin.target = parts[0];
            const std::wstring_view all = identity.relaunchCommand;
            // Les arguments sont repris tels quels, après le premier élément.
            std::size_t end = all.starts_with(L'"') ? all.find(L'"', 1) : all.find(L' ');
            if (end != std::wstring_view::npos) {
                end += all.starts_with(L'"') ? 1 : 0;
                const std::size_t start = all.find_first_not_of(L' ', end);
                if (start != std::wstring_view::npos) {
                    pin.arguments = all.substr(start);
                }
            }
        }
    } else if (!identity.packaged) {
        pin.target = identity.executablePath;
    }
    pin.name = AppName(pin);
    return pin;
}

std::wstring AppName(const Pin& pin) {
    if (!pin.name.empty()) {
        return pin.name;
    }
    std::wstring name;
    if (!pin.appUserModelId.empty()) {
        name = ShellDisplayName(kAppsFolder + pin.appUserModelId);
    }
    if (name.empty() && !pin.target.empty()) {
        name = ShellDisplayName(pin.target);
        if (name.empty()) {
            name = std::filesystem::path(pin.target).stem().wstring();
        }
    }
    return name.empty() ? L"Application" : name;
}

IconPtr PinIcon(IconLoader& icons, const Pin& pin, int size) {
    IconPtr icon;
    // Un raccourci à arguments (application web, par exemple) a sa propre icône.
    if (!pin.shortcut.empty() && !pin.arguments.empty() && FileExists(pin.shortcut)) {
        icon = icons.FromShellItem(pin.shortcut, size);
    }
    if (!icon && pin.target.empty() && !pin.appUserModelId.empty()) {
        icon = icons.FromShellItem(kAppsFolder + pin.appUserModelId, size);
    }
    if (!icon && !pin.target.empty()) {
        icon = icons.FromShellItem(pin.target, size);
    }
    if (!icon && !pin.appUserModelId.empty()) {
        icon = icons.FromShellItem(kAppsFolder + pin.appUserModelId, size);
    }
    if (!icon && !pin.shortcut.empty()) {
        icon = icons.FromShellItem(pin.shortcut, size);
    }
    return icon;
}

bool LaunchPin(HWND owner, const Pin& pin) noexcept {
    try {
        std::wstring file;
        std::wstring arguments;
        if (FileExists(pin.shortcut)) {
            file = pin.shortcut;  // garde le dossier de travail et les options
        } else if (!pin.target.empty()) {
            file = pin.target;
            arguments = pin.arguments;
        } else if (!pin.appUserModelId.empty()) {
            file = kAppsFolder + pin.appUserModelId;
        } else {
            return false;
        }
        std::wstring directory;
        if (file == pin.target) {
            directory = std::filesystem::path(file).parent_path().wstring();
        }
        SHELLEXECUTEINFOW info{};
        info.cbSize = sizeof(info);
        info.fMask = SEE_MASK_NOASYNC;
        info.hwnd = owner;
        info.lpFile = file.c_str();
        info.lpParameters = arguments.empty() ? nullptr : arguments.c_str();
        info.lpDirectory = directory.empty() ? nullptr : directory.c_str();
        info.nShow = SW_SHOWNORMAL;
        return ShellExecuteExW(&info) != FALSE;  // Windows affiche l'erreur
    } catch (...) {
        return false;
    }
}

std::vector<Pin> ReadWindowsPins() {
    PWSTR raw = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &raw);
    const CoString appData(raw);
    std::vector<Pin> pins;
    if (FAILED(hr)) {
        return pins;
    }
    const std::filesystem::path folder =
        std::filesystem::path(appData.get()) /
        L"Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar";
    std::vector<std::filesystem::path> shortcuts;
    std::error_code error;
    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end;
         it.increment(error)) {
        if (_wcsicmp(it->path().extension().c_str(), L".lnk") == 0) {
            shortcuts.push_back(it->path());
        }
    }
    std::sort(shortcuts.begin(), shortcuts.end());
    for (const std::filesystem::path& path : shortcuts) {
        Pin pin = ReadShortcut(path);
        if (pin.launchable()) {
            pins.push_back(std::move(pin));
        }
    }
    return pins;
}

}  // namespace seventaskbar
