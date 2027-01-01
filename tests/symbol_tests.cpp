// Essais des symboles de la zone de notification : dessinés hors écran, puis mesurés
// au pixel.

#include <windows.h>

#include <d2d1_1.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "render/bar_background.h"
#include "render/metrics.h"
#include "render/notification_paint.h"

using Microsoft::WRL::ComPtr;
using namespace seventaskbar;

namespace {

int failures = 0;

void Check(bool condition, const char* name, int dpi, int level) {
    std::printf("%s  %s (%d ppp, niveau %d)\n", condition ? "ok   " : "ECHEC", name, dpi, level);
    if (!condition) {
        ++failures;
    }
}

struct Columns {
    int first = -1;
    int last = -1;
};

// Colonnes occupées par les pixels blancs de la batterie, dans une case de 24 unités.
Columns BatteryColumns(IWICImagingFactory* imaging, ID2D1Factory* factory, int dpi, int level,
                       bool charging) {
    const int width = ScaleDip(24, dpi);
    const int height = ScaleDip(kBarHeightDip, dpi);
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> target;
    ComPtr<ID2D1DeviceContext> context;
    if (FAILED(imaging->CreateBitmap(static_cast<UINT>(width), static_cast<UINT>(height),
                                     GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand,
                                     &bitmap)) ||
        FAILED(factory->CreateWicBitmapRenderTarget(
            bitmap.Get(),
            D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                96.0f, 96.0f),
            &target)) ||
        FAILED(target.As(&context))) {
        return {};
    }
    NotificationVisual visual;
    ZoneItemVisual item;
    item.item.kind = ZoneKind::SystemIcon;
    item.item.bounds = {0, 0, width, height};
    item.system = SystemIconKind::Battery;
    visual.items.push_back(item);
    visual.status.hasBattery = true;
    visual.status.battery = level;
    visual.status.charging = charging;
    GlowText text;
    context->BeginDraw();
    context->Clear(D2D1::ColorF(0x000000));
    PaintNotificationArea(context.Get(), visual, dpi, text);
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(width) * height);
    if (FAILED(context->EndDraw()) ||
        FAILED(bitmap->CopyPixels(nullptr, static_cast<UINT>(width) * 4,
                                  static_cast<UINT>(pixels.size() * 4),
                                  reinterpret_cast<BYTE*>(pixels.data())))) {
        return {};
    }
    Columns found;
    for (int x = 0; x < width; ++x) {
        for (int y = 0; y < height; ++y) {
            if ((pixels[static_cast<std::size_t>(y) * width + x] & 0xFFFFFFu) == 0xFFFFFFu) {
                found.first = found.first < 0 ? x : found.first;
                found.last = x;
                break;
            }
        }
    }
    return found;
}

// La barre devant un fond uni, 40 lignes de `width` pixels (0xRRGGBB).
std::vector<std::uint32_t> RenderBar(IWICImagingFactory* imaging, ID2D1Factory* factory,
                                     std::uint32_t behind, UINT width, const BarEnds& ends) {
    constexpr UINT kHeight = 40;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> target;
    ComPtr<ID2D1DeviceContext> context;
    ComPtr<ID2D1Bitmap> back;
    const D2D1_PIXEL_FORMAT format =
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    std::vector<std::uint32_t> pixels(std::size_t{width} * kHeight, 0xFF000000u | behind);
    if (FAILED(imaging->CreateBitmap(width, kHeight, GUID_WICPixelFormat32bppPBGRA,
                                     WICBitmapCacheOnDemand, &bitmap)) ||
        FAILED(factory->CreateWicBitmapRenderTarget(
            bitmap.Get(),
            D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, format, 96.0f, 96.0f),
            &target)) ||
        FAILED(target.As(&context)) ||
        FAILED(target->CreateBitmap(D2D1::SizeU(width, kHeight), pixels.data(), width * 4,
                                    D2D1::BitmapProperties(format), &back))) {
        return {};
    }
    ComPtr<ID2D1Effect> effect;
    context->BeginDraw();
    context->Clear(D2D1::ColorF(0x000000));
    PaintBarBackground(context.Get(), static_cast<float>(width), static_cast<float>(kHeight), 1.0f,
                       0xFF74B8FCu, 1.0f, back.Get(), effect, ends);
    if (FAILED(context->EndDraw()) ||
        FAILED(bitmap->CopyPixels(nullptr, width * 4, width * kHeight * 4,
                                  reinterpret_cast<BYTE*>(pixels.data())))) {
        return {};
    }
    for (std::uint32_t& pixel : pixels) {
        pixel &= 0xFFFFFFu;
    }
    return pixels;
}

bool Near(std::uint32_t a, std::uint32_t b) {
    for (const int shift : {0, 8, 16}) {
        const int gap = static_cast<int>((a >> shift) & 0xFF) - static_cast<int>((b >> shift) & 0xFF);
        if (gap < -2 || gap > 2) {
            return false;
        }
    }
    return true;
}

// Relevé sous Windows 7 : filet sombre, liseré clair, puis un corps uniforme.
void BarTests(IWICImagingFactory* imaging, ID2D1Factory* factory) {
    struct Sample {
        std::uint32_t behind, dark, light, body;
    };
    constexpr Sample kSamples[] = {
        {0x000000, 0x040608, 0x6B6F72, 0x090F14}, {0x808080, 0x272F37, 0xA0ACB8, 0x617589},
        {0xFFFFFF, 0x4A5865, 0xD4E9FE, 0xB8DBFD}, {0xFF0000, 0x3A0D11, 0xBD7980, 0x91202B},
        {0x00FF00, 0x124E27, 0x81DCA1, 0x2DC462}, {0x0000FF, 0x05083D, 0x6E72C2, 0x0D1499},
        {0x1E8CF0, 0x13314C, 0x83AFD8, 0x307ABE},
    };
    for (const Sample& sample : kSamples) {
        const std::vector<std::uint32_t> column =
            RenderBar(imaging, factory, sample.behind, 1, {});
        bool same = column.size() == 40 && Near(column[0], sample.dark) &&
                    Near(column[1], sample.light);
        for (std::size_t y = 2; same && y < column.size(); ++y) {
            same = Near(column[y], sample.body);
        }
        std::printf("%s  barre devant %06X comme sous Windows 7\n", same ? "ok   " : "ECHEC",
                    sample.behind);
        if (!same && column.size() == 40) {
            std::printf("       %06X %06X %06X\n", column[0], column[1], column[20]);
        }
        failures += same ? 0 : 1;
    }
    // Bouts assombris, relevés devant du blanc ; les deux filets du haut ne le sont pas.
    struct End {
        int x;
        std::uint32_t body;
    };
    constexpr End kEnds[] = {{2, 0x8EA9C3},  {52, 0x8EA9C3}, {70, 0x9DBAD7},
                             {80, 0xAACAE9}, {90, 0xB4D7F8}, {100, 0xB8DBFD}};
    constexpr int kWidth = 300;
    const std::vector<std::uint32_t> bar =
        RenderBar(imaging, factory, 0xFFFFFF, kWidth, {54, kWidth - 54});
    bool ends = bar.size() == kWidth * 40u;
    for (const End& end : kEnds) {
        for (const int x : {end.x, kWidth - 1 - end.x}) {  // symétrique
            for (const int y : {2, 20, 39}) {
                ends = ends && Near(bar[static_cast<std::size_t>(y) * kWidth + x], end.body);
            }
            ends = ends && Near(bar[static_cast<std::size_t>(x)], 0x4A5865) &&
                   Near(bar[static_cast<std::size_t>(kWidth + x)], 0xD4E9FE);
        }
    }
    std::printf("%s  bouts de la barre assombris comme sous Windows 7\n", ends ? "ok   " : "ECHEC");
    failures += ends ? 0 : 1;
}

}  // namespace

int main() {
    ComPtr<IWICImagingFactory> imaging;
    ComPtr<ID2D1Factory> factory;
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&imaging))) ||
        FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()))) {
        std::printf("ECHEC  dessin hors écran indisponible\n");
        return 2;
    }
    for (const int dpi : {96, 120, 144, 168, 192}) {
        const int cell = ScaleDip(24, dpi);
        for (const int level : {0, 10, 50, 100}) {
            const Columns alone = BatteryColumns(imaging.Get(), factory.Get(), dpi, level, false);
            const int right = cell - 1 - alone.last;
            // Autant de vide des deux côtés, à un pixel près.
            Check(alone.first > 0 && (alone.first == right || alone.first == right + 1),
                  "batterie débranchée au milieu de sa case", dpi, level);
        }
    }
    // Mesuré sous Windows 7 à 100 % : colonnes 8 à 16 débranchée ; sur secteur, la prise
    // occupe la droite et l'ensemble va de 5 à 17.
    const Columns alone = BatteryColumns(imaging.Get(), factory.Get(), 96, 80, false);
    Check(alone.first == 8 && alone.last == 16, "débranchée, comme Windows 7", 96, 80);
    const Columns plugged = BatteryColumns(imaging.Get(), factory.Get(), 96, 80, true);
    Check(plugged.first == 5 && plugged.last == 17, "sur secteur, inchangée", 96, 80);
    BarTests(imaging.Get(), factory.Get());
    std::printf("%d échec(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
