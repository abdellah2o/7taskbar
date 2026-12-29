#include "shell/icons.h"

#include <appmodel.h>
#include <propkey.h>
#include <propsys.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <atomic>
#include <type_traits>
#include <utility>

#include "core/icon_color.h"
#include "win/handles.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr UINT kIconQueryTimeoutMs = 100;
constexpr wchar_t kUwpFrameClass[] = L"ApplicationFrameWindow";
constexpr wchar_t kExplorerFolderClass[] = L"CabinetWClass";

struct BitmapDeleter {
    void operator()(HBITMAP bitmap) const noexcept { DeleteObject(bitmap); }
};
using UniqueBitmap = std::unique_ptr<std::remove_pointer_t<HBITMAP>, BitmapDeleter>;

struct ScreenDc {
    HDC dc = GetDC(nullptr);
    ~ScreenDc() {
        if (dc) {
            ReleaseDC(nullptr, dc);
        }
    }
};

std::wstring WindowString(IPropertyStore* store, const PROPERTYKEY& key) {
    PROPVARIANT value;
    PropVariantInit(&value);
    std::wstring result;
    if (SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_LPWSTR && value.pwszVal) {
        result = value.pwszVal;
    }
    PropVariantClear(&value);
    return result;
}

}  // namespace

WindowIdentity IdentifyWindow(HWND window) {
    WindowIdentity identity;
    ComPtr<IPropertyStore> store;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&store)))) {
        identity.appUserModelId = WindowString(store.Get(), PKEY_AppUserModel_ID);
        identity.relaunchCommand =
            WindowString(store.Get(), PKEY_AppUserModel_RelaunchCommand);
    }

    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    const UniqueHandle process(
        OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId));
    if (process) {
        wchar_t path[1024];
        DWORD length = static_cast<DWORD>(std::size(path));
        if (QueryFullProcessImageNameW(process.get(), 0, path, &length)) {
            identity.executablePath.assign(path, length);
        }
        wchar_t aumid[APPLICATION_USER_MODEL_ID_MAX_LENGTH];
        UINT32 aumidLength = static_cast<UINT32>(std::size(aumid));
        if (GetApplicationUserModelId(process.get(), &aumidLength, aumid) == ERROR_SUCCESS) {
            identity.packaged = true;
            if (identity.appUserModelId.empty()) {
                identity.appUserModelId = aumid;
            }
        }
    }

    // La fenêtre d'une application UWP appartient à ApplicationFrameHost : seule
    // la propriété de la fenêtre désigne la vraie application.
    wchar_t className[64] = {};
    GetClassNameW(window, className, static_cast<int>(std::size(className)));
    // Les fenêtres de dossiers ne déclarent pas leur identifiant, alors que le
    // raccourci épinglé de l'Explorateur le porte.
    if (identity.appUserModelId.empty() &&
        std::wstring_view(className) == kExplorerFolderClass) {
        identity.appUserModelId = L"Microsoft.Windows.Explorer";
    }
    if (std::wstring_view(className) == kUwpFrameClass) {
        identity.packaged = true;
        identity.executablePath.clear();
    }
    return identity;
}

HICON QueryWindowIcon(HWND window) noexcept {
    if (!IsHungAppWindow(window)) {
        for (const WPARAM kind : {ICON_BIG, ICON_SMALL2, ICON_SMALL}) {
            DWORD_PTR result = 0;
            if (!SendMessageTimeoutW(window, WM_GETICON, kind, 0,
                                     SMTO_ABORTIFHUNG | SMTO_BLOCK, kIconQueryTimeoutMs,
                                     &result)) {
                break;  // la fenêtre ne répond pas : inutile d'insister
            }
            if (result) {
                return reinterpret_cast<HICON>(result);
            }
        }
    }
    for (const int index : {GCLP_HICON, GCLP_HICONSM}) {
        if (const ULONG_PTR icon = GetClassLongPtrW(window, index)) {
            return reinterpret_cast<HICON>(icon);
        }
    }
    return nullptr;
}

std::uint64_t NewIconId() noexcept {
    // Plusieurs IconLoader coexistent (boutons, icônes hébergées) : un compteur
    // par chargeur donnait les mêmes identifiants, et le cache du rendu affichait
    // alors l'image de l'un à la place de l'autre.
    static std::atomic<std::uint64_t> next{1};
    return next.fetch_add(1, std::memory_order_relaxed);
}

IconPtr IconFromPixels(unsigned width, unsigned height, std::vector<std::uint32_t> pixels) {
    if (width == 0 || height == 0 ||
        pixels.size() != static_cast<std::size_t>(width) * height) {
        return nullptr;
    }
    auto image = std::make_shared<IconImage>();
    image->id = NewIconId();
    image->width = width;
    image->height = height;
    image->pixels = std::move(pixels);
    image->glow = DominantColor(image->pixels);
    return image;
}

IconLoader::IconLoader() noexcept {
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(&factory_));
}

IconPtr IconLoader::FromIcon(HICON icon, unsigned maxSize) {
    ComPtr<IWICBitmap> bitmap;
    ComPtr<IWICFormatConverter> converter;
    if (!factory_ || !icon || FAILED(factory_->CreateBitmapFromHICON(icon, &bitmap)) ||
        FAILED(factory_->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(bitmap.Get(), GUID_WICPixelFormat32bppPBGRA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom))) {
        return nullptr;
    }
    auto image = std::make_shared<IconImage>();
    if (FAILED(converter->GetSize(&image->width, &image->height)) || image->width == 0 ||
        image->height == 0 || image->width > 1024 || image->height > 1024) {
        return nullptr;
    }
    ComPtr<IWICBitmapSource> source = converter;
    const UINT longest = std::max(image->width, image->height);
    if (maxSize != 0 && longest > maxSize) {
        const auto reduced = [&](UINT side) { return std::max(1u, side * maxSize / longest); };
        const UINT width = reduced(image->width);
        const UINT height = reduced(image->height);
        ComPtr<IWICBitmapScaler> scaler;
        if (FAILED(factory_->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(converter.Get(), width, height,
                                      WICBitmapInterpolationModeFant))) {
            return nullptr;
        }
        image->width = width;
        image->height = height;
        source = scaler;
    }
    image->pixels.resize(static_cast<std::size_t>(image->width) * image->height);
    if (FAILED(source->CopyPixels(
            nullptr, image->width * 4, static_cast<UINT>(image->pixels.size() * 4),
            reinterpret_cast<BYTE*>(image->pixels.data())))) {
        return nullptr;
    }
    image->id = NewIconId();
    image->glow = DominantColor(image->pixels);
    return image;
}

IconPtr IconLoader::FromShellItem(const std::wstring& parsingName, int size) {
    ComPtr<IShellItemImageFactory> item;
    if (FAILED(SHCreateItemFromParsingName(parsingName.c_str(), nullptr,
                                           IID_PPV_ARGS(&item)))) {
        return nullptr;
    }
    HBITMAP raw = nullptr;
    if (FAILED(item->GetImage(SIZE{size, size}, SIIGBF_ICONONLY, &raw))) {
        return nullptr;
    }
    const UniqueBitmap bitmap(raw);

    BITMAP description{};
    if (!GetObjectW(bitmap.get(), sizeof(description), &description) ||
        description.bmWidth <= 0 || description.bmHeight == 0 ||
        description.bmWidth > 1024 || description.bmHeight > 1024) {
        return nullptr;
    }
    auto image = std::make_shared<IconImage>();
    image->width = static_cast<unsigned>(description.bmWidth);
    image->height = static_cast<unsigned>(description.bmHeight);
    image->pixels.resize(static_cast<std::size_t>(image->width) * image->height);

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = description.bmWidth;
    info.bmiHeader.biHeight = -description.bmHeight;  // de haut en bas
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    const ScreenDc screen;
    if (!screen.dc || !GetDIBits(screen.dc, bitmap.get(), 0, image->height,
                                 image->pixels.data(), &info, DIB_RGB_COLORS)) {
        return nullptr;
    }
    // Sans canal alpha (tout à zéro), l'image est opaque.
    if (std::all_of(image->pixels.begin(), image->pixels.end(),
                    [](std::uint32_t p) { return (p >> 24) == 0; })) {
        for (std::uint32_t& pixel : image->pixels) {
            pixel |= 0xFF000000u;
        }
    }
    // Windows renvoie ici de l'alpha direct ; Direct2D attend du prémultiplié
    // (sans conversion, les bords semi-transparents ressortent en liseré clair).
    PremultiplyIfStraight(image->pixels);
    image->id = NewIconId();
    image->glow = DominantColor(image->pixels);
    return image;
}

}  // namespace seventaskbar
