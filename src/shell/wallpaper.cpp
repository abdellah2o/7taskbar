#include "shell/wallpaper.h"

#include <windows.h>

#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <atomic>
#include <cstring>

#include "core/wallpaper_layout.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

struct CoString {
    wchar_t* text = nullptr;
    ~CoString() { CoTaskMemFree(text); }
};

std::wstring TranscodedPath() {
    wchar_t* folder = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &folder))) {
        path = std::wstring(folder) + L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper";
    }
    CoTaskMemFree(folder);
    return path;
}

struct Settings {
    std::wstring path;
    WallpaperFit fit = WallpaperFit::Fill;
    COLORREF background = 0;
};

std::optional<Settings> QuerySettings(const Rect& monitor) {
    ComPtr<IDesktopWallpaper> wallpaper;
    if (FAILED(CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&wallpaper)))) {
        return std::nullopt;
    }
    Settings settings;
    DESKTOP_WALLPAPER_POSITION position = DWPOS_FILL;
    if (FAILED(wallpaper->GetPosition(&position)) ||
        FAILED(wallpaper->GetBackgroundColor(&settings.background))) {
        return std::nullopt;
    }
    settings.fit = static_cast<WallpaperFit>(position);
    // L'image de l'écran visé ; à défaut, celle commune à tous les écrans.
    UINT count = 0;
    if (SUCCEEDED(wallpaper->GetMonitorDevicePathCount(&count))) {
        for (UINT i = 0; i < count && settings.path.empty(); ++i) {
            CoString id;
            RECT rect{};
            if (SUCCEEDED(wallpaper->GetMonitorDevicePathAt(i, &id.text)) &&
                SUCCEEDED(wallpaper->GetMonitorRECT(id.text, &rect)) &&
                Rect{rect.left, rect.top, rect.right, rect.bottom} == monitor) {
                CoString path;
                if (SUCCEEDED(wallpaper->GetWallpaper(id.text, &path.text)) && path.text) {
                    settings.path = path.text;
                }
            }
        }
    }
    if (settings.path.empty()) {
        CoString path;
        if (SUCCEEDED(wallpaper->GetWallpaper(nullptr, &path.text)) && path.text) {
            settings.path = path.text;
        }
    }
    return settings;
}

ComPtr<IWICBitmapSource> Decode(IWICImagingFactory* factory, const std::wstring& path) {
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    if (path.empty() ||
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
    return converter;
}

// Copie la partie de `image`, placée en `placed`, qui recouvre la zone.
bool CopyInto(IWICBitmapSource* image, const Rect& placed, WallpaperStrip& strip) {
    const Rect overlap = Intersect(placed, strip.area);
    if (overlap.right <= overlap.left) {
        return true;
    }
    const WICRect source{overlap.left - placed.left, overlap.top - placed.top,
                         overlap.right - overlap.left, overlap.bottom - overlap.top};
    const UINT stride = static_cast<UINT>(strip.width()) * 4;
    const std::size_t offset =
        static_cast<std::size_t>(overlap.top - strip.area.top) * stride +
        static_cast<std::size_t>(overlap.left - strip.area.left) * 4;
    const UINT size = static_cast<UINT>(strip.pixels.size() - offset);
    return SUCCEEDED(image->CopyPixels(&source, stride, size, strip.pixels.data() + offset));
}

bool Paint(IWICImagingFactory* factory, IWICBitmapSource* image, const Settings& settings,
           const Rect& monitor, WallpaperStrip& strip) {
    UINT width = 0;
    UINT height = 0;
    if (FAILED(image->GetSize(&width, &height)) || width == 0 || height == 0) {
        return false;
    }
    const Rect desktop{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                       GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                       GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    const Rect placed = PlaceWallpaper(settings.fit, static_cast<int>(width),
                                       static_cast<int>(height), monitor, desktop);
    if (settings.fit == WallpaperFit::Tile) {
        for (int top = placed.top; top < strip.area.bottom; top += static_cast<int>(height)) {
            for (int left = placed.left; left < strip.area.right;
                 left += static_cast<int>(width)) {
                const Rect tile{left, top, left + static_cast<int>(width),
                                top + static_cast<int>(height)};
                if (!CopyInto(image, tile, strip)) {
                    return false;
                }
            }
        }
        return true;
    }
    const UINT placedWidth = static_cast<UINT>(placed.right - placed.left);
    const UINT placedHeight = static_cast<UINT>(placed.bottom - placed.top);
    if (placedWidth == width && placedHeight == height) {
        return CopyInto(image, placed, strip);
    }
    ComPtr<IWICBitmapScaler> scaler;
    if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(image, placedWidth, placedHeight,
                                  WICBitmapInterpolationModeHighQualityCubic))) {
        return false;
    }
    return CopyInto(scaler.Get(), placed, strip);
}

std::wstring ReadRegistryString(const wchar_t* key, const wchar_t* name) {
    wchar_t value[MAX_PATH * 2] = {};
    DWORD size = sizeof(value) - sizeof(wchar_t);
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ |
                                                       RRF_NOEXPAND,
                     nullptr, value, &size) != ERROR_SUCCESS) {
        return {};
    }
    return value;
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

std::optional<WallpaperStrip> ReadWallpaper(const Rect& monitor, const Rect& area) noexcept {
    static std::atomic<std::uint64_t> nextId{1};
    try {
        if (area.right <= area.left || area.bottom <= area.top) {
            return std::nullopt;
        }
        const std::optional<Settings> settings = QuerySettings(monitor);
        if (!settings) {
            return std::nullopt;
        }
        WallpaperStrip strip;
        strip.area = area;
        strip.pixels.resize(static_cast<std::size_t>(strip.width()) * strip.height() * 4);
        // La couleur de fond sous l'image (bandes de l'ajustement « Ajuster »...).
        const std::uint8_t fill[4] = {GetBValue(settings->background),
                                      GetGValue(settings->background),
                                      GetRValue(settings->background), 0xFF};
        for (std::size_t i = 0; i < strip.pixels.size(); i += 4) {
            std::memcpy(&strip.pixels[i], fill, 4);
        }
        // Sans image : une couleur unie.
        if (!settings->path.empty()) {
            ComPtr<IWICImagingFactory> factory;
            if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                                        CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) {
                return std::nullopt;
            }
            // L'image choisie, sinon la copie que Windows en a faite.
            bool painted = false;
            for (const std::wstring& path : {settings->path, TranscodedPath()}) {
                if (const ComPtr<IWICBitmapSource> image = Decode(factory.Get(), path)) {
                    painted = Paint(factory.Get(), image.Get(), *settings, monitor, strip);
                    if (painted) {
                        break;
                    }
                }
            }
            if (!painted) {
                return std::nullopt;
            }
        }
        // Une image transparente est posée sur la couleur de fond, comme sur le
        // bureau : les pixels prémultipliés deviennent opaques.
        for (std::size_t i = 0; i < strip.pixels.size(); i += 4) {
            const unsigned alpha = strip.pixels[i + 3];
            for (int c = 0; c < 3; ++c) {
                strip.pixels[i + c] = static_cast<std::uint8_t>(
                    strip.pixels[i + c] + (fill[c] * (255u - alpha) + 127u) / 255u);
            }
            strip.pixels[i + 3] = 0xFF;
        }
        strip.id = nextId++;
        return strip;
    } catch (...) {
        return std::nullopt;
    }
}

std::wstring WallpaperFingerprint() noexcept {
    try {
        constexpr const wchar_t* kDesktop = L"Control Panel\\Desktop";
        const std::wstring path = ReadRegistryString(kDesktop, L"Wallpaper");
        return path + L"|" + ReadRegistryString(kDesktop, L"WallpaperStyle") + L"|" +
               ReadRegistryString(kDesktop, L"TileWallpaper") + L"|" +
               ReadRegistryString(L"Control Panel\\Colors", L"Background") + L"|" +
               WriteTime(path) + L"|" + WriteTime(TranscodedPath());
    } catch (...) {
        return {};
    }
}

}  // namespace seventaskbar
