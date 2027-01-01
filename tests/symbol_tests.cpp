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
                                     std::uint32_t behind, UINT width, const BarEnds& ends,
                                     const NotificationVisual& zone = {}) {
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
    GlowText text;
    PaintNotificationArea(context.Get(), zone, 96, text);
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

bool Near(std::uint32_t a, std::uint32_t b, int most = 2) {
    for (const int shift : {0, 8, 16}) {
        const int gap = static_cast<int>((a >> shift) & 0xFF) - static_cast<int>((b >> shift) & 0xFF);
        if (gap < -most || gap > most) {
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

// Bouton « Afficher le bureau » relevé sous Windows 7, pixel par pixel.
void ShowDesktopTests(IWICImagingFactory* imaging, ID2D1Factory* factory) {
    struct Sample {
        std::uint32_t behind;
        int x, y;
        std::uint32_t seen[3];  // au repos, survolé, enfoncé
    };
    constexpr Sample kSamples[] = {
        {0x808080, 0, 0, {0x445260, 0x445260, 0x445260}},
        {0x808080, 0, 15, {0x35404B, 0x35404B, 0x35404B}},
        {0x808080, 0, 38, {0x414E5B, 0x414E5B, 0x414E5B}},
        {0x808080, 1, 1, {0xB2B7BC, 0xD4D9DF, 0xEAEDEF}},
        {0x808080, 1, 10, {0x9CA3AA, 0xBFC7CF, 0xDEE2E6}},
        {0x808080, 1, 24, {0x5E6B78, 0x8191A1, 0xBBC4CD}},
        {0x808080, 1, 38, {0x8E9CAA, 0x97A4B1, 0xC7CED5}},
        {0x808080, 3, 3, {0x818992, 0xB6BFC8, 0xDCE0E5}},
        {0x808080, 3, 9, {0x5A6571, 0x94A2AF, 0xCAD0D7}},
        {0x808080, 5, 5, {0x6C7680, 0xA7B2BD, 0xD4DADF}},
        {0x808080, 7, 3, {0x767F88, 0xB0BAC4, 0xD9DDE2}},
        {0x808080, 8, 8, {0x44515E, 0x8998A7, 0xC4CCD3}},
        {0x808080, 8, 20, {0x455462, 0x728496, 0xB4BEC7}},
        {0x808080, 8, 30, {0x516172, 0x6E8093, 0xB1BBC5}},
        {0x808080, 8, 37, {0x5F7286, 0x6E8093, 0xB0BAC4}},
        {0x808080, 8, 38, {0x99A5B2, 0xA1ADB9, 0xCCD3D9}},
        {0x808080, 11, 2, {0x727B85, 0xAEB8C2, 0xD8DDE2}},
        {0x808080, 11, 6, {0x596470, 0x99A6B3, 0xCDD4DA}},
        {0x808080, 13, 2, {0x9AA1A8, 0xC5CCD4, 0xE3E7EA}},
        {0x808080, 13, 14, {0x5E6A76, 0x8F9DAB, 0xC5CCD4}},
        {0x808080, 13, 34, {0x939FAB, 0xA1ADB9, 0xCCD2D9}},
        {0x808080, 14, 10, {0x35404B, 0x35404B, 0x35404B}},
        {0x808080, 14, 39, {0x414F5C, 0x414F5C, 0x414F5C}},
        {0x1E8CF0, 0, 0, {0x225685, 0x225685, 0x225685}},
        {0x1E8CF0, 0, 15, {0x1A4368, 0x1A4368, 0x1A4368}},
        {0x1E8CF0, 0, 38, {0x20517F, 0x20517F, 0x20517F}},
        {0x1E8CF0, 1, 1, {0xA5B9CA, 0xC6DAED, 0xE3EDF6}},
        {0x1E8CF0, 1, 10, {0x8BA5BD, 0xABC9E4, 0xD4E3F1}},
        {0x1E8CF0, 1, 24, {0x3E6E9A, 0x5995CB, 0xA7C6E3}},
        {0x1E8CF0, 1, 38, {0x6CA0CF, 0x77A7D4, 0xB6D0E8}},
        {0x1E8CF0, 3, 3, {0x6C8CA9, 0x9FC1E1, 0xD1E1F0}},
        {0x1E8CF0, 3, 9, {0x3D6890, 0x73A5D3, 0xB9D2E9}},
        {0x1E8CF0, 5, 5, {0x53799B, 0x8CB5DB, 0xC7DBED}},
        {0x1E8CF0, 7, 3, {0x5F81A1, 0x97BCDE, 0xCDDFEF}},
        {0x1E8CF0, 8, 8, {0x235480, 0x649BCE, 0xB2CDE7}},
        {0x1E8CF0, 8, 20, {0x225788, 0x4789C5, 0x9DC0E0}},
        {0x1E8CF0, 8, 30, {0x28659E, 0x4185C3, 0x99BDDF}},
        {0x1E8CF0, 8, 37, {0x2F77BA, 0x4185C3, 0x98BDDF}},
        {0x1E8CF0, 8, 38, {0x79A9D4, 0x84B0D8, 0xBCD4EA}},
        {0x1E8CF0, 11, 2, {0x5A7E9F, 0x95BBDE, 0xCCDEEF}},
        {0x1E8CF0, 11, 6, {0x3D678F, 0x7AA9D5, 0xBED5EB}},
        {0x1E8CF0, 13, 2, {0x8AA3BB, 0xB3CEE7, 0xDAE8F4}},
        {0x1E8CF0, 13, 14, {0x416D95, 0x6CA1D1, 0xB3CEE7}},
        {0x1E8CF0, 13, 34, {0x76A2CA, 0x84B0D8, 0xBCD4EA}},
        {0x1E8CF0, 14, 10, {0x1A4368, 0x1A4368, 0x1A4368}},
        {0x1E8CF0, 14, 39, {0x205280, 0x205280, 0x205280}},
    };
    constexpr int kWidth = 300;
    constexpr int kLeft = kWidth - 15;
    const char* names[] = {"au repos", "survole", "enfonce"};
    for (const std::uint32_t behind : {0x808080u, 0x1E8CF0u}) {
        for (int state = 0; state < 3; ++state) {
            NotificationVisual zone;
            ZoneItemVisual item;
            item.item.kind = ZoneKind::ShowDesktop;
            item.item.bounds = {kLeft, 0, kWidth, 40};
            item.hover = state > 0;
            item.pressed = state == 2;
            zone.items.push_back(item);
            const std::vector<std::uint32_t> bar =
                RenderBar(imaging, factory, behind, kWidth, {54, 200, kLeft}, zone);
            bool same = bar.size() == kWidth * 40u;
            for (const Sample& sample : kSamples) {
                if (!same || sample.behind != behind) {
                    continue;
                }
                const std::uint32_t got =
                    bar[static_cast<std::size_t>(sample.y) * kWidth + kLeft + sample.x];
                if (!Near(got, sample.seen[state], 5)) {
                    same = false;
                    std::printf("       (%d, %d) : %06X au lieu de %06X\n", sample.x, sample.y, got,
                                sample.seen[state]);
                }
            }
            std::printf("%s  bouton du bureau %s devant %06X comme sous Windows 7\n",
                        same ? "ok   " : "ECHEC", names[state], behind);
            failures += same ? 0 : 1;
        }
    }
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
    ShowDesktopTests(imaging.Get(), factory.Get());
    std::printf("%d échec(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
