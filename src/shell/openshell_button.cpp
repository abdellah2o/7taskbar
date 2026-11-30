#include "shell/openshell_button.h"

#include <windows.h>

#include <wincodec.h>
#include <wrl/client.h>

#include <atomic>

#include "core/color.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr wchar_t kSettingsKey[] = L"Software\\OpenShell\\StartMenu\\Settings";
// Taille maximale acceptée, pour ne pas décoder n'importe quoi.
constexpr UINT kMaxSide = 1024;

std::wstring ReadString(const wchar_t* name) {
    wchar_t value[MAX_PATH * 2] = {};
    DWORD size = sizeof(value) - sizeof(wchar_t);
    if (RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, name,
                     RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, value,
                     &size) != ERROR_SUCCESS) {
        return {};
    }
    return value;
}

std::optional<DWORD> ReadDword(const wchar_t* name) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, name, RRF_RT_REG_DWORD, nullptr, &value,
                     &size) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    return value;
}

bool ReadEnabled() {
    DWORD value = 1;  // absent : Open-Shell affiche son bouton
    DWORD size = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, L"EnableStartButton", RRF_RT_REG_DWORD,
                 nullptr, &value, &size);
    return value != 0;
}

// Chemin de l'image si Open-Shell est réglé sur un bouton personnalisé.
std::wstring ButtonPath() {
    if (!ReadEnabled() || ReadString(L"StartButtonType") != L"CustomButton") {
        return {};
    }
    const std::wstring raw = ReadString(L"StartButtonPath");
    if (raw.empty()) {
        return {};
    }
    wchar_t expanded[MAX_PATH * 2] = {};
    const DWORD length = ExpandEnvironmentStringsW(raw.c_str(), expanded,
                                                   static_cast<DWORD>(std::size(expanded)));
    return length > 0 && length <= std::size(expanded) ? std::wstring(expanded) : raw;
}

std::wstring WriteTime(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
        return L"-";
    }
    return std::to_wstring(data.ftLastWriteTime.dwHighDateTime) + L"." +
           std::to_wstring(data.ftLastWriteTime.dwLowDateTime) + L"." +
           std::to_wstring(data.nFileSizeLow);
}

}  // namespace

IconPtr LoadOpenShellButton() noexcept {
    // Identifiants à part de ceux des icônes, qui partagent le cache du rendu.
    static std::atomic<std::uint64_t> nextId{0x8000000000000000ull};
    try {
        const std::wstring path = ButtonPath();
        if (path.empty()) {
            return nullptr;
        }
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&factory))) ||
            FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                      WICDecodeMetadataCacheOnDemand,
                                                      &decoder)) ||
            FAILED(decoder->GetFrame(0, &frame)) ||
            FAILED(factory->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
                                         WICBitmapDitherTypeNone, nullptr, 0.0,
                                         WICBitmapPaletteTypeCustom))) {
            return nullptr;
        }
        auto image = std::make_shared<IconImage>();
        if (FAILED(converter->GetSize(&image->width, &image->height)) || image->width == 0 ||
            image->height == 0 || image->width > kMaxSide || image->height > kMaxSide) {
            return nullptr;
        }
        image->pixels.resize(static_cast<std::size_t>(image->width) * image->height);
        if (FAILED(converter->CopyPixels(nullptr, image->width * 4,
                                         static_cast<UINT>(image->pixels.size() * 4),
                                         reinterpret_cast<BYTE*>(image->pixels.data())))) {
            return nullptr;
        }
        image->id = nextId++;
        return image;
    } catch (...) {
        return nullptr;
    }
}

std::optional<std::uint32_t> ReadOpenShellMenuColor() noexcept {
    const std::optional<DWORD> overridden = ReadDword(L"GlassOverride");
    const std::optional<DWORD> color = ReadDword(L"GlassColor");
    if (!overridden || *overridden == 0 || !color) {
        return std::nullopt;
    }
    return ColorRefToArgb(*color);
}

std::wstring OpenShellButtonFingerprint() noexcept {
    try {
        const std::wstring path = ButtonPath();
        return path + L"|" + WriteTime(path);
    } catch (...) {
        return {};
    }
}

}  // namespace seventaskbar
