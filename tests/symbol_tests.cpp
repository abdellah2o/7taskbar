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
    std::printf("%d échec(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
