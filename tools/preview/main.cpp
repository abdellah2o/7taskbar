// Dessine la barre et ses boutons hors écran dans un PNG, pour régler le rendu
// sans toucher à la barre des tâches. Le fond simule un bureau flouté.
//
// Usage : render_preview <sortie.png> [dpi] [RRGGBB | auto] [exe...]
//         render_preview --menu <sortie.png> [dpi] [exe]
//         render_preview --ico <sortie.ico>   (icône de l'application)
//         render_preview --etats <sortie.png> [dpi] [largeur] [exe]
//           (un état par ligne : bouton et zone de droite, repos en premier)
// « auto » (défaut) prend la couleur que la barre utiliserait et l'affiche.
// Les icônes des exécutables sont demandées à Windows ; sans exécutable, des
// icônes unies sont fabriquées.

#include <windows.h>

#include <d2d1_1.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <memory>
#include <string>
#include <vector>

#include "core/geometry.h"
#include "core/icon_color.h"
#include "core/jump_menu_layout.h"
#include "core/layout.h"
#include "core/native_reveal.h"
#include "core/start_button.h"
#include "render/bar_background.h"
#include "render/buttons.h"
#include "render/calendar_paint.h"
#include "render/app_icon.h"
#include "render/gradients.h"
#include "render/hide_button_paint.h"
#include "render/jump_menu_paint.h"
#include "render/metrics.h"
#include "render/notification_paint.h"
#include "render/orb.h"
#include "render/peek_paint.h"
#include "render/volume_paint.h"
#include "render/window_frame.h"
#include "shell/accent.h"
#include "shell/icons.h"

using Microsoft::WRL::ComPtr;
using namespace seventaskbar;

namespace {

IconPtr SolidIcon(std::uint32_t argb) {
    auto icon = std::make_shared<IconImage>();
    icon->id = NewIconId();
    icon->width = icon->height = 64;
    icon->pixels.assign(64 * 64, 0u);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            const int dx = x - 32;
            const int dy = y - 32;
            if (dx * dx + dy * dy < 30 * 30) {
                icon->pixels[static_cast<std::size_t>(y * 64 + x)] = argb;
            }
        }
    }
    icon->glow = DominantColor(icon->pixels);
    return icon;
}

// La barre devant ce qui est déjà dessiné, `top` pixels sous le haut de l'image.
void PaintBar(ID2D1DeviceContext* context, int width, int height, int top, float line,
              std::uint32_t color, const BarEnds& ends = {}, int dpi = 96) {
    ComPtr<ID2D1Bitmap> behind;
    ComPtr<ID2D1Effect> effect;
    const D2D1_RECT_U area{0, static_cast<UINT32>(top), static_cast<UINT32>(width),
                           static_cast<UINT32>(top + height)};
    context->Flush();
    if (FAILED(context->CreateBitmap(
            D2D1::SizeU(static_cast<UINT32>(width), static_cast<UINT32>(height)),
            D2D1::BitmapProperties(
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
            &behind)) ||
        FAILED(behind->CopyFromRenderTarget(nullptr, context, &area))) {
        behind.Reset();
    }
    PaintBarBackground(context, static_cast<float>(width), static_cast<float>(height), line,
                       color, 1.0f, behind.Get(), effect, ends, dpi);
}

bool SavePng(ID2D1Bitmap1* readback, D2D1_SIZE_U size, const wchar_t* output);

struct Sample {
    bool running = true;
    bool active = false;
    bool pressed = false;
    float hover = 0.0f;
    float cursor = 0.5f;  // position du curseur dans le bouton, 0 à 1
    float attention = 0.0f;
    int windows = 1;
};

// L'ordre est décrit dans docs/m3.md.
constexpr Sample kSamples[] = {
    {false},
    {},
    {true, true},
    {true, false, false, 1.0f, 0.2f},
    {true, false, false, 1.0f, 0.8f},
    {true, true, false, 1.0f, 0.5f},
    {true, true, true, 1.0f, 0.5f},
    {true, false, false, 0.0f, 0.5f, 1.0f},
    {true, false, false, 0.0f, 0.5f, 0.2f},
    {true, false, false, 0.0f, 0.5f, 0.0f, 2},
    {true, true, false, 0.0f, 0.5f, 0.0f, 3},
    {false, false, false, 1.0f, 0.5f},
};

bool Render(const wchar_t* output, int dpi, std::uint32_t color,
            const std::vector<IconPtr>& icons) {
    ComPtr<ID3D11Device> d3d;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                 D3D11_SDK_VERSION, &d3d, nullptr, nullptr))) {
        return false;
    }
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<ID2D1Device> device;
    ComPtr<ID2D1DeviceContext> context;
    if (FAILED(d3d.As(&dxgi)) || FAILED(D2D1CreateDevice(dxgi.Get(), nullptr, &device)) ||
        FAILED(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context))) {
        return false;
    }

    const int startZone = ScaleDip(kStartZoneWidthDip, dpi);
    const int buttonWidth = ScaleDip(kButtonWidthDip, dpi);
    const int gap = ScaleDip(kButtonGapDip, dpi);
    const int height = ScaleDip(kBarHeightDip, dpi);
    const int count = static_cast<int>(std::size(kSamples));
    const int width = startZone + count * (buttonWidth + gap) + 8;

    const D2D1_PIXEL_FORMAT format =
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT>(width), static_cast<UINT>(height));
    ComPtr<ID2D1Bitmap1> target;
    ComPtr<ID2D1Bitmap1> readback;
    if (FAILED(context->CreateBitmap(
            size, nullptr, 0,
            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format), &target)) ||
        FAILED(context->CreateBitmap(
            size, nullptr, 0,
            D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, format),
            &readback))) {
        return false;
    }
    context->SetTarget(target.Get());
    context->BeginDraw();
    context->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f));

    const D2D1_GRADIENT_STOP desktop[] = {
        {0.0f, D2D1::ColorF(0.20f, 0.45f, 0.62f)},
        {1.0f, D2D1::ColorF(0.10f, 0.28f, 0.50f)},
    };
    if (const auto brush =
            VerticalGradient(context.Get(), 0.0f, static_cast<float>(height), desktop)) {
        context->FillRectangle(D2D1::RectF(0.0f, 0.0f, static_cast<float>(width),
                                           static_cast<float>(height)),
                               brush.Get());
    }
    const float line = LineWidth(dpi);
    PaintBar(context.Get(), width, height, 0, line, color);
    DrawOrb(context.Get(),
            D2D1::Point2F(StartButtonCenter(startZone, dpi),
                          static_cast<float>(height) * 0.5f),
            static_cast<float>(height) * kOrbRadiusRatio, OrbState::Normal);

    const std::vector<Rect> rects = LayoutButtons(
        startZone, width, height,
        std::vector<float>(static_cast<std::size_t>(count), 1.0f), buttonWidth, gap);
    for (std::size_t i = 0; i < rects.size(); ++i) {
        const Sample& sample = kSamples[i];
        ButtonVisual button;
        button.bounds = rects[i];
        button.icon = icons[i % icons.size()];
        button.running = sample.running;
        button.active = sample.active;
        button.pressed = sample.pressed;
        button.hover = sample.hover;
        button.cursorX = static_cast<float>(rects[i].left) +
                         sample.cursor * static_cast<float>(rects[i].right - rects[i].left);
        button.attention = sample.attention;
        button.windows = sample.windows;

        ComPtr<ID2D1Bitmap1> bitmap;
        if (button.icon) {
            context->CreateBitmap(
                D2D1::SizeU(button.icon->width, button.icon->height),
                button.icon->pixels.data(), button.icon->width * 4,
                D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, format), &bitmap);
        }
        DrawTaskButton(context.Get(), button, bitmap.Get(), ScaleDip(kIconSizeDip, dpi),
                       line);
    }
    if (FAILED(context->EndDraw()) ||
        FAILED(readback->CopyFromBitmap(nullptr, target.Get(), nullptr))) {
        return false;
    }
    return SavePng(readback.Get(), size, output);
}

bool SavePng(ID2D1Bitmap1* readback, D2D1_SIZE_U size, const wchar_t* output) {
    D2D1_MAPPED_RECT mapped{};
    if (FAILED(readback->Map(D2D1_MAP_OPTIONS_READ, &mapped))) {
        return false;
    }
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID pixelFormat = GUID_WICPixelFormat32bppBGRA;
    const bool saved =
        SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&wic))) &&
        SUCCEEDED(wic->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromFilename(output, GENERIC_WRITE)) &&
        SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
        SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
        SUCCEEDED(frame->Initialize(nullptr)) &&
        SUCCEEDED(frame->SetSize(size.width, size.height)) &&
        SUCCEEDED(frame->SetPixelFormat(&pixelFormat)) &&
        SUCCEEDED(frame->WritePixels(size.height, mapped.pitch, mapped.pitch * size.height,
                                     mapped.bits)) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    readback->Unmap();
    return saved;
}

int Run(int argc, wchar_t** argv) {
    if (argc < 2) {
        std::fputws(L"usage : render_preview <sortie.png> [dpi] [RRGGBB|auto] [exe...]\n", stderr);
        return 2;
    }
    const int dpi = argc > 2 ? static_cast<int>(std::wcstol(argv[2], nullptr, 10)) : 96;
    std::uint32_t color = 0xFF3A6EA5u;
    if (argc > 3 && std::wstring(argv[3]) != L"auto") {
        color = 0xFF000000u | static_cast<std::uint32_t>(std::wcstoul(argv[3], nullptr, 16));
    } else if (const auto system = QueryGlassColor()) {
        color = *system;
        std::wprintf(L"couleur du systeme : 0x%08X\n", color);
    } else {
        std::fputws(L"couleur du systeme indisponible : valeur de secours\n", stdout);
    }
    if (dpi < 96 || dpi > 480) {
        return 2;
    }

    std::vector<IconPtr> icons;
    IconLoader loader;
    for (int i = 4; i < argc; ++i) {
        if (IconPtr icon = loader.FromShellItem(argv[i], ScaleDip(kIconSizeDip, dpi))) {
            icons.push_back(std::move(icon));
        }
    }
    if (icons.empty()) {
        icons = {SolidIcon(0xFFE8A317u), SolidIcon(0xFF2E9E4Fu),
                 SolidIcon(0xFFC0392Bu), SolidIcon(0xFF8A8A8Au)};
    }
    return Render(argv[1], dpi, color, icons) ? 0 : 1;
}

// Deux menus de bouton côte à côte, au-dessus d'un morceau de barre : le premier
// avec « Épingler » survolé et « Réduire », le second avec « Désépingler »,
// « Restaurer » et « Fermer » survolé.
bool RenderMenu(const wchar_t* output, int dpi, std::uint32_t color, const IconPtr& icon) {
    ComPtr<ID3D11Device> d3d;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                 D3D11_SDK_VERSION, &d3d, nullptr, nullptr))) {
        return false;
    }
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<ID2D1Device> device;
    ComPtr<ID2D1DeviceContext> context;
    if (FAILED(d3d.As(&dxgi)) || FAILED(D2D1CreateDevice(dxgi.Get(), nullptr, &device)) ||
        FAILED(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context))) {
        return false;
    }
    JumpMenuText text;
    struct Variant {
        bool pinned;
        bool minimized;
        int hover;
    };
    const Variant variants[] = {{false, false, 1}, {true, true, 3}};
    std::vector<JumpMenuLayout> layouts;
    std::vector<std::vector<std::wstring>> labels;
    for (const Variant& v : variants) {
        labels.push_back({L"Bloc-notes",
                          v.pinned ? L"Désépingler de la barre des tâches"
                                   : L"Épingler à la barre des tâches",
                          v.minimized ? L"Restaurer" : L"Réduire", L"Fermer la fenêtre"});
        std::vector<int> widths;
        for (const std::wstring& label : labels.back()) {
            widths.push_back(static_cast<int>(std::ceil(text.Measure(label, dpi))));
        }
        layouts.push_back(LayoutJumpMenu(widths, dpi));
    }
    const int margin = ScaleDip(16, dpi);
    const int barHeight = ScaleDip(kBarHeightDip, dpi);
    int width = margin;
    int menuHeight = 0;
    for (const JumpMenuLayout& layout : layouts) {
        width += layout.width + margin;
        menuHeight = std::max(menuHeight, layout.height);
    }
    const int height = margin + menuHeight + ScaleDip(kJumpGapDip, dpi) + barHeight;

    const D2D1_PIXEL_FORMAT format =
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT>(width), static_cast<UINT>(height));
    ComPtr<ID2D1Bitmap1> target;
    ComPtr<ID2D1Bitmap1> readback;
    ComPtr<ID2D1Bitmap1> iconBitmap;
    if (FAILED(context->CreateBitmap(
            size, nullptr, 0,
            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format), &target)) ||
        FAILED(context->CreateBitmap(
            size, nullptr, 0,
            D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, format),
            &readback)) ||
        FAILED(context->CreateBitmap(D2D1::SizeU(icon->width, icon->height),
                                     icon->pixels.data(), icon->width * 4,
                                     D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, format),
                                     &iconBitmap))) {
        return false;
    }
    context->SetTarget(target.Get());
    context->BeginDraw();
    const D2D1_GRADIENT_STOP desktop[] = {
        {0.0f, D2D1::ColorF(0.24f, 0.50f, 0.66f)},
        {1.0f, D2D1::ColorF(0.10f, 0.28f, 0.50f)},
    };
    if (const auto brush =
            VerticalGradient(context.Get(), 0.0f, static_cast<float>(height), desktop)) {
        context->FillRectangle(
            D2D1::RectF(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)),
            brush.Get());
    }
    const float line = LineWidth(dpi);
    context->SetTransform(
        D2D1::Matrix3x2F::Translation(0.0f, static_cast<float>(height - barHeight)));
    PaintBar(context.Get(), width, barHeight, height - barHeight, line, color);

    int left = margin;
    for (std::size_t m = 0; m < layouts.size(); ++m) {
        const JumpMenuLayout& layout = layouts[m];
        const Variant& v = variants[m];
        JumpMenuVisual visual;
        visual.dpi = dpi;
        visual.colorization = color;
        visual.panel = layout.panel;
        const JumpGlyph glyphs[] = {JumpGlyph::AppIcon, v.pinned ? JumpGlyph::Unpin : JumpGlyph::Pin,
                                    v.minimized ? JumpGlyph::Restore : JumpGlyph::Minimize,
                                    JumpGlyph::Close};
        for (std::size_t i = 0; i < layout.items.size(); ++i) {
            JumpMenuItemVisual item;
            item.bounds = layout.items[i];
            item.glyph = layout.glyphs[i];
            item.text = layout.texts[i];
            item.label = labels[m][i];
            item.glyphKind = glyphs[i];
            item.appIcon = iconBitmap.Get();
            item.hover = static_cast<int>(i) == v.hover;
            visual.items.push_back(std::move(item));
        }
        context->SetTransform(D2D1::Matrix3x2F::Translation(
            static_cast<float>(left), static_cast<float>(margin + menuHeight - layout.height)));
        PaintJumpMenu(context.Get(), visual, static_cast<float>(layout.width),
                      static_cast<float>(layout.height), text);
        left += layout.width + margin;
    }
    context->SetTransform(D2D1::IdentityMatrix());
    if (FAILED(context->EndDraw()) ||
        FAILED(readback->CopyFromBitmap(nullptr, target.Get(), nullptr))) {
        return false;
    }
    return SavePng(readback.Get(), size, output);
}

// Un état par ligne, chaque ligne étant une barre entière de `width` pixels :
// un bouton à gauche (après la zone Démarrer) et la zone de droite, aux
// positions de la barre réelle. La première ligne est l'état de repos, pour
// mesurer l'effet de chaque état par différence.
struct StateRow {
    Sample button;
    int zoneItem = -1;  // élément de la zone survolé, -1 : aucun
    bool zonePressed = false;
};

bool RenderStates(const wchar_t* output, int dpi, int width, std::uint32_t color,
                  const IconPtr& icon) {
    ComPtr<ID3D11Device> d3d;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                 D3D11_SDK_VERSION, &d3d, nullptr, nullptr))) {
        return false;
    }
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<ID2D1Device> device;
    ComPtr<ID2D1DeviceContext> context;
    if (FAILED(d3d.As(&dxgi)) || FAILED(D2D1CreateDevice(dxgi.Get(), nullptr, &device)) ||
        FAILED(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context))) {
        return false;
    }
    GlowText text;
    const std::wstring time = L"20:29";
    const std::wstring date = L"09/12/2026";
    const int height = ScaleDip(kBarHeightDip, dpi);
    // Comme la barre : flèche, une icône d'application, trois indicateurs,
    // horloge et bureau.
    const RightZoneMetrics dip;
    const RightZoneMetrics metrics{ScaleDip(dip.arrow, dpi), ScaleDip(dip.icon, dpi),
                                   ScaleDip(dip.gap, dpi), ScaleDip(dip.showDesktop, dpi),
                                   ScaleDip(dip.clockGap, dpi), ScaleDip(dip.desktopGap, dpi),
                                   ScaleDip(dip.languageGap, dpi)};
    RightZoneContent content;
    content.trayIcons = 1;
    content.systemIcons = 3;
    content.clockWidth = static_cast<int>(std::ceil(MeasureClock(text, time, date, dpi))) +
                         ScaleDip(kClockPaddingDip, dpi);
    const std::wstring language = L"FR";
    content.languageWidth = LanguageButtonWidth(text, language, dpi);
    const RightZoneLayout zone = LayoutRightZone(width, height, metrics, content);

    const Sample pin{false};
    const Sample inactive{};
    const StateRow rows[] = {
        {pin},
        {{false, false, false, 1.0f, 0.5f}},
        {{false, false, true, 1.0f, 0.5f}},
        {inactive},
        {{true, true}},
        {{true, false, false, 1.0f, 0.37f}},
        {{true, false, false, 0.0f, 0.5f, 0.0f, 3}},
        {pin, 1},
        {pin, 1, true},
        {pin, 4},
        {pin, 4, true},
        {pin, 6},
        {pin, 6, true},
        {pin, 7},
        {pin, 7, true},
        {pin, 0},
        {pin, 0, true},
    };
    const int count = static_cast<int>(std::size(rows));
    const D2D1_PIXEL_FORMAT format =
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    const D2D1_SIZE_U size =
        D2D1::SizeU(static_cast<UINT>(width), static_cast<UINT>(height * count));
    ComPtr<ID2D1Bitmap1> target;
    ComPtr<ID2D1Bitmap1> readback;
    ComPtr<ID2D1Bitmap1> iconBitmap;
    if (FAILED(context->CreateBitmap(
            size, nullptr, 0,
            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format), &target)) ||
        FAILED(context->CreateBitmap(
            size, nullptr, 0,
            D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, format),
            &readback)) ||
        FAILED(context->CreateBitmap(D2D1::SizeU(icon->width, icon->height),
                                     icon->pixels.data(), icon->width * 4,
                                     D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, format),
                                     &iconBitmap))) {
        return false;
    }
    context->SetTarget(target.Get());
    context->BeginDraw();
    context->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f));
    const float line = LineWidth(dpi);
    const int startZone = ScaleDip(kStartZoneWidthDip, dpi);
    const int buttonWidth = ScaleDip(kButtonWidthDip, dpi);
    for (int i = 0; i < count; ++i) {
        const StateRow& row = rows[i];
        context->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, static_cast<float>(i * height)));
        // Fond uni, proche du verre de la barre de Windows 7 sur son fond d'écran.
        ComPtr<ID2D1SolidColorBrush> fill;
        if (SUCCEEDED(context->CreateSolidColorBrush(D2D1::ColorF(0.16f, 0.47f, 0.78f), &fill))) {
            context->FillRectangle(D2D1::RectF(0.0f, 0.0f, static_cast<float>(width),
                                               static_cast<float>(height)),
                                   fill.Get());
        }
        PaintBar(context.Get(), width, height, i * height, line, color,
                 BarEndsFor(startZone, zone.items.front().bounds.left,
                            zone.items.back().bounds.left, dpi),
                 dpi);

        ButtonVisual button;
        button.bounds = {startZone, 0, startZone + buttonWidth, height};
        button.icon = icon;
        button.running = row.button.running;
        button.active = row.button.active;
        button.pressed = row.button.pressed;
        button.hover = row.button.hover;
        button.cursorX = static_cast<float>(startZone) +
                         row.button.cursor * static_cast<float>(buttonWidth);
        button.windows = row.button.windows;
        DrawTaskButton(context.Get(), button, iconBitmap.Get(), ScaleDip(kIconSizeDip, dpi),
                       line, nullptr, dpi);

        NotificationVisual visual;
        visual.time = time;
        visual.date = date;
        visual.language = language;
        visual.status.hasAudio = true;
        visual.status.volume = 80;
        visual.status.network = NetworkKind::Wired;
        visual.status.hasBattery = true;
        visual.status.battery = 100;
        const SystemIconKind kinds[] = {SystemIconKind::Battery, SystemIconKind::Network,
                                        SystemIconKind::Volume};
        for (std::size_t k = 0; k < zone.items.size(); ++k) {
            ZoneItemVisual item;
            item.item = zone.items[k];
            item.hover = static_cast<int>(k) == row.zoneItem;
            item.pressed = item.hover && row.zonePressed;
            if (item.item.kind == ZoneKind::SystemIcon) {
                item.system = kinds[std::min<std::size_t>(
                    static_cast<std::size_t>(item.item.index), std::size(kinds) - 1)];
            }
            visual.items.push_back(std::move(item));
        }
        PaintNotificationArea(context.Get(), visual, dpi, text);
    }
    context->SetTransform(D2D1::IdentityMatrix());
    if (FAILED(context->EndDraw()) ||
        FAILED(readback->CopyFromBitmap(nullptr, target.Get(), nullptr))) {
        return false;
    }
    // Positions des éléments de la zone, pour la comparaison.
    for (const ZoneItem& item : zone.items) {
        std::wprintf(L"zone %d.%d : %d a %d\n", static_cast<int>(item.kind), item.index,
                     item.bounds.left, item.bounds.right - 1);
    }
    std::wprintf(L"bouton : %d a %d\n", startZone, startZone + buttonWidth - 1);
    return SavePng(readback.Get(), size, output);
}

// render_preview --etats <sortie.png> [dpi] [largeur] [exe]
int RunStates(int argc, wchar_t** argv) {
    if (argc < 3) {
        return 2;
    }
    const int dpi = argc > 3 ? static_cast<int>(std::wcstol(argv[3], nullptr, 10)) : 96;
    const int width = argc > 4 ? static_cast<int>(std::wcstol(argv[4], nullptr, 10)) : 1920;
    if (dpi < 96 || dpi > 480 || width < 400 || width > 8000) {
        return 2;
    }
    const std::uint32_t color = QueryGlassColor().value_or(0xFF3A6EA5u);
    IconPtr icon;
    if (argc > 5) {
        IconLoader loader;
        icon = loader.FromShellItem(argv[5], ScaleDip(kIconSizeDip, dpi));
    }
    if (!icon) {
        icon = SolidIcon(0xFFE8C35Au);
    }
    return RenderStates(argv[2], dpi, width, color, icon) ? 0 : 1;
}

// render_preview --menu <sortie.png> [dpi] [exe]
int RunMenu(int argc, wchar_t** argv) {
    if (argc < 3) {
        return 2;
    }
    const int dpi = argc > 3 ? static_cast<int>(std::wcstol(argv[3], nullptr, 10)) : 96;
    if (dpi < 96 || dpi > 480) {
        return 2;
    }
    const std::uint32_t color = QueryGlassColor().value_or(0xFF3A6EA5u);
    IconPtr icon;
    if (argc > 4) {
        IconLoader loader;
        icon = loader.FromShellItem(argv[4], ScaleDip(kJumpGlyphDip, dpi));
    }
    if (!icon) {
        icon = SolidIcon(0xFF2E9E4Fu);
    }
    return RenderMenu(argv[2], dpi, color, icon) ? 0 : 1;
}

// Encode des pixels BGRA (alpha non prémultiplié, de haut en bas) en PNG.
std::vector<std::uint8_t> EncodePng(const std::vector<std::uint8_t>& pixels, int size) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    const UINT side = static_cast<UINT>(size);
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&wic))) ||
        FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) ||
        FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(side, side)) || FAILED(frame->SetPixelFormat(&format)) ||
        FAILED(frame->WritePixels(side, side * 4, static_cast<UINT>(pixels.size()),
                                  const_cast<BYTE*>(pixels.data()))) ||
        FAILED(frame->Commit()) || FAILED(encoder->Commit())) {
        return {};
    }
    STATSTG stat{};
    if (FAILED(stream->Stat(&stat, STATFLAG_NONAME))) {
        return {};
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(stat.cbSize.QuadPart));
    LARGE_INTEGER zero{};
    ULONG read = 0;
    if (FAILED(stream->Seek(zero, STREAM_SEEK_SET, nullptr)) ||
        FAILED(stream->Read(bytes.data(), static_cast<ULONG>(bytes.size()), &read)) ||
        read != bytes.size()) {
        return {};
    }
    return bytes;
}

// Entrée d'icône classique : en-tête DIB (hauteur doublée), pixels de bas en
// haut, puis masque 1 bit (1 : transparent).
std::vector<std::uint8_t> EncodeDib(const std::vector<std::uint8_t>& pixels, int size) {
    std::vector<std::uint8_t> bytes;
    const auto put32 = [&bytes](std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            bytes.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        }
    };
    const auto put16 = [&bytes](std::uint16_t v) {
        bytes.push_back(static_cast<std::uint8_t>(v));
        bytes.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    const std::uint32_t maskStride = static_cast<std::uint32_t>((size + 31) / 32 * 4);
    const auto side = static_cast<std::uint32_t>(size);
    put32(40);
    put32(side);
    put32(side * 2);
    put16(1);
    put16(32);
    put32(0);
    put32(side * side * 4 + maskStride * side);
    put32(0);
    put32(0);
    put32(0);
    put32(0);
    for (int y = size - 1; y >= 0; --y) {
        const auto row = static_cast<std::size_t>(y) * side * 4;
        bytes.insert(bytes.end(), pixels.begin() + static_cast<std::ptrdiff_t>(row),
                     pixels.begin() + static_cast<std::ptrdiff_t>(row + side * 4));
    }
    for (int y = size - 1; y >= 0; --y) {
        std::vector<std::uint8_t> mask(maskStride, 0);
        for (int x = 0; x < size; ++x) {
            const auto alpha = pixels[(static_cast<std::size_t>(y) * side + x) * 4 + 3];
            if (alpha == 0) {
                mask[static_cast<std::size_t>(x / 8)] |= static_cast<std::uint8_t>(0x80 >> (x % 8));
            }
        }
        bytes.insert(bytes.end(), mask.begin(), mask.end());
    }
    return bytes;
}

// render_preview --ico <sortie.ico> : icône de l'application (orbe « 7 »),
// dessinée par code, en plusieurs tailles (PNG pour 256 px).
int RunIco(int argc, wchar_t** argv) {
    if (argc < 3) {
        return 2;
    }
    constexpr int kSizes[] = {16, 20, 24, 32, 40, 48, 64, 256};
    std::vector<std::vector<std::uint8_t>> images;
    for (const int size : kSizes) {
        const std::vector<std::uint8_t> pixels = RenderAppIcon(size, AppIconKind::Orb);
        if (pixels.empty()) {
            return 1;
        }
        images.push_back(size == 256 ? EncodePng(pixels, size) : EncodeDib(pixels, size));
        if (images.back().empty()) {
            return 1;
        }
    }
    std::vector<std::uint8_t> file;
    const auto put16 = [&file](std::uint16_t v) {
        file.push_back(static_cast<std::uint8_t>(v));
        file.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    const auto put32 = [&file](std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            file.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        }
    };
    const auto count = static_cast<std::uint16_t>(images.size());
    put16(0);
    put16(1);
    put16(count);
    std::uint32_t offset = 6u + 16u * count;
    for (std::size_t i = 0; i < images.size(); ++i) {
        const int size = kSizes[i];
        file.push_back(static_cast<std::uint8_t>(size >= 256 ? 0 : size));
        file.push_back(static_cast<std::uint8_t>(size >= 256 ? 0 : size));
        file.push_back(0);
        file.push_back(0);
        put16(1);
        put16(32);
        put32(static_cast<std::uint32_t>(images[i].size()));
        put32(offset);
        offset += static_cast<std::uint32_t>(images[i].size());
    }
    for (const auto& image : images) {
        file.insert(file.end(), image.begin(), image.end());
    }
    std::FILE* out = nullptr;
    if (_wfopen_s(&out, argv[2], L"wb") != 0 || !out) {
        return 1;
    }
    const bool written = std::fwrite(file.data(), 1, file.size(), out) == file.size();
    std::fclose(out);
    return written ? 0 : 1;
}

// Rend `paint` hors écran sur un fond uni et l'enregistre.
template <typename Paint>
bool RenderOffscreen(const wchar_t* output, int width, int height, const D2D1_COLOR_F& back,
                     const Paint& paint) {
    ComPtr<ID3D11Device> d3d;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<ID2D1Device> device;
    ComPtr<ID2D1DeviceContext> context;
    if (width <= 0 || height <= 0 ||
        FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                 D3D11_SDK_VERSION, &d3d, nullptr, nullptr)) ||
        FAILED(d3d.As(&dxgi)) || FAILED(D2D1CreateDevice(dxgi.Get(), nullptr, &device)) ||
        FAILED(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context))) {
        return false;
    }
    const D2D1_PIXEL_FORMAT format =
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT>(width), static_cast<UINT>(height));
    ComPtr<ID2D1Bitmap1> target;
    ComPtr<ID2D1Bitmap1> readback;
    if (FAILED(context->CreateBitmap(
            size, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format),
            &target)) ||
        FAILED(context->CreateBitmap(
            size, nullptr, 0,
            D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, format),
            &readback))) {
        return false;
    }
    context->SetTarget(target.Get());
    context->BeginDraw();
    context->Clear(back);
    paint(context.Get());
    if (FAILED(context->EndDraw()) ||
        FAILED(readback->CopyFromBitmap(nullptr, target.Get(), nullptr))) {
        return false;
    }
    return SavePng(readback.Get(), size, output);
}

// render_preview --apercu <sortie.png> <largeur> <hauteur> <gris 0-255>
//                <gauche,haut,droite,bas,a|i|m>... : plaques de l'aperçu (active,
// inactive, maximisée), de l'arrière vers l'avant, sur un fond uni. Deux rendus, sur
// noir et sur blanc, suffisent à retrouver l'opacité et la couleur du verre.
int RunPeek(int argc, wchar_t** argv) {
    if (argc < 7) {
        return 2;
    }
    const auto number = [&](int i) { return static_cast<int>(std::wcstol(argv[i], nullptr, 10)); };
    const int width = number(3);
    const int height = number(4);
    const float gray = static_cast<float>(number(5)) / 255.0f;
    std::vector<PeekSheet> sheets;
    for (int i = 6; i < argc; ++i) {
        PeekSheet sheet;
        wchar_t kind = L'i';
        if (swscanf_s(argv[i], L"%f,%f,%f,%f,%c", &sheet.rect.left, &sheet.rect.top,
                      &sheet.rect.right, &sheet.rect.bottom, &kind, 1u) != 5) {
            return 2;
        }
        sheet.active = kind == L'a';
        sheet.maximized = kind == L'm';
        sheets.push_back(sheet);
    }
    const bool done = RenderOffscreen(
        argv[2], width, height, D2D1::ColorF(gray, gray, gray), [&](ID2D1DeviceContext* context) {
            PaintPeekGlass(context, sheets, 1.0f,
                           D2D1::RectF(0.0f, 0.0f, static_cast<float>(width),
                                       static_cast<float>(height)));
        });
    return done ? 0 : 1;
}

// render_preview --symboles <sortie.png> <ppp> [couleur RRVVBB] : la flèche et chaque
// état des indicateurs de la zone de notification, une case de 24 unités chacun.
int RunSymbols(int argc, wchar_t** argv) {
    if (argc < 4) {
        return 2;
    }
    const int dpi = static_cast<int>(std::wcstol(argv[3], nullptr, 10));
    const auto back = static_cast<UINT32>(argc > 4 ? std::wcstoul(argv[4], nullptr, 16) : 0x144A80);
    struct State {
        ZoneKind kind = ZoneKind::SystemIcon;
        SystemIconKind system = SystemIconKind::Network;
        SystemStatus status;
    };
    std::vector<State> states;
    states.push_back({ZoneKind::Arrow, SystemIconKind::Network, {}});
    const auto battery = [&](int level, bool charging) {
        State s{ZoneKind::SystemIcon, SystemIconKind::Battery, {}};
        s.status.battery = level;
        s.status.charging = charging;
        states.push_back(s);
    };
    battery(100, true);
    battery(100, false);
    battery(50, false);
    battery(10, false);
    const auto network = [&](NetworkKind kind, int bars) {
        State s{ZoneKind::SystemIcon, SystemIconKind::Network, {}};
        s.status.network = kind;
        s.status.signalBars = bars;
        states.push_back(s);
    };
    for (int bars = 0; bars <= kSignalBars; ++bars) {
        network(NetworkKind::Wireless, bars);
    }
    network(NetworkKind::Wireless, -1);  // force inconnue
    network(NetworkKind::Wired, -1);
    network(NetworkKind::None, -1);
    const auto volume = [&](int level, bool muted, bool audio) {
        State s{ZoneKind::SystemIcon, SystemIconKind::Volume, {}};
        s.status.volume = level;
        s.status.muted = muted;
        s.status.hasAudio = audio;
        states.push_back(s);
    };
    volume(0, false, true);
    volume(20, false, true);
    volume(50, false, true);
    volume(90, false, true);
    volume(50, true, true);
    volume(0, false, false);

    const int cell = ScaleDip(24, dpi);
    const int height = ScaleDip(kBarHeightDip, dpi);
    GlowText text;
    const bool done = RenderOffscreen(
        argv[2], cell * static_cast<int>(states.size()), height, D2D1::ColorF(back),
        [&](ID2D1DeviceContext* context) {
            int x = 0;
            for (const State& state : states) {
                NotificationVisual visual;
                ZoneItemVisual item;
                item.item.kind = state.kind;
                item.item.bounds = {x, 0, x + cell, height};
                item.system = state.system;
                visual.items.push_back(item);
                visual.status = state.status;
                PaintNotificationArea(context, visual, dpi, text);
                x += cell;
            }
        });
    return done ? 0 : 1;
}

// render_preview --masquer <sortie.png> <ppp> [couleur RRVVBB] : le bouton posé sur la
// barre de Windows, au repos, survolé et enfoncé, puis en languette sur son bord.
int RunHideButton(int argc, wchar_t** argv) {
    if (argc < 4) {
        return 2;
    }
    const int dpi = static_cast<int>(std::wcstol(argv[3], nullptr, 10));
    const auto back = static_cast<UINT32>(argc > 4 ? std::wcstoul(argv[4], nullptr, 16) : 0x1F4FB4);
    const int width = ScaleDip(kHideButtonWidthDip, dpi);
    const int height = ScaleDip(kHideButtonHeightDip, dpi);
    const int margin = ScaleDip(9, dpi);
    GlowText text;
    const bool done = RenderOffscreen(
        argv[2], 6 * width + 7 * margin, height + 2 * margin, D2D1::ColorF(back),
        [&](ID2D1DeviceContext* context) {
            for (int state = 0; state < 6; ++state) {
                const bool tab = state >= 3;
                const int tall = tab ? ScaleDip(kHideTabHeightDip, dpi) : height;
                context->SetTransform(D2D1::Matrix3x2F::Translation(
                    static_cast<float>(margin + state * (width + margin)),
                    static_cast<float>(margin)));
                PaintHideButton(context, static_cast<float>(width), static_cast<float>(tall),
                                dpi, tab, state % 3 > 0, state % 3 == 2, text);
            }
        });
    return done ? 0 : 1;
}

// Fond uni flouté : ce que reçoit le cadre de verre.
ComPtr<ID2D1Bitmap1> SolidBehind(ID2D1DeviceContext* context, const Size& dip, int dpi,
                                 std::uint32_t rgb) {
    const auto width = static_cast<UINT32>(ScaleDip(dip.width, dpi));
    const auto height = static_cast<UINT32>(ScaleDip(dip.height, dpi));
    const std::vector<std::uint32_t> pixels(static_cast<std::size_t>(width) * height,
                                            0xFF000000u | rgb);
    ComPtr<ID2D1Bitmap1> bitmap;
    context->CreateBitmap(D2D1::SizeU(width, height), pixels.data(), width * 4,
                          D2D1::BitmapProperties1(
                              D2D1_BITMAP_OPTIONS_NONE,
                              D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                                D2D1_ALPHA_MODE_PREMULTIPLIED)),
                          &bitmap);
    return bitmap;
}

// Dessine une fenêtre et son ombre au milieu d'une marge de 20 unités.
template <typename Paint>
int RunPanel(const wchar_t* output, const Size& dip, int dpi, std::uint32_t back,
             const Paint& paint) {
    const int margin = ScaleDip(kPanelShadowDip, dpi);
    const int width = ScaleDip(dip.width, dpi);
    const int height = ScaleDip(dip.height, dpi);
    const bool done = RenderOffscreen(
        output, width + 2 * margin, height + 2 * margin, D2D1::ColorF(back),
        [&](ID2D1DeviceContext* context) {
            const auto m = static_cast<float>(margin);
            PaintWindowShadow(context,
                              D2D1::RectF(m, m, m + static_cast<float>(width),
                                          m + static_cast<float>(height)),
                              true, LineWidth(dpi));
            AeroPanelStyle style;
            style.dpi = dpi;
            const ComPtr<ID2D1Bitmap1> behind = SolidBehind(context, dip, dpi, back);
            style.behind = behind.Get();
            context->SetTransform(D2D1::Matrix3x2F::Translation(m, m));
            paint(context, style);
        });
    return done ? 0 : 1;
}

// render_preview --volume <sortie.png> <ppp> <fond RRVVBB> <volume> [état]
// État : repos, survol, coupe, son, appareil, muet, muet-appui, lien.
int RunVolume(int argc, wchar_t** argv) {
    if (argc < 6) {
        return 2;
    }
    const int dpi = static_cast<int>(std::wcstol(argv[3], nullptr, 10));
    const auto back = static_cast<std::uint32_t>(std::wcstoul(argv[4], nullptr, 16));
    const std::wstring state = argc > 6 ? argv[6] : L"repos";
    VolumeVisual visual;
    visual.volume = static_cast<int>(std::wcstol(argv[5], nullptr, 10));
    visual.mixer = L"Mélangeur";
    visual.onThumb = state == L"survol";
    visual.muted = state == L"coupe";
    visual.peak = state == L"son" ? 0.5f : 0.0f;
    visual.hover = state == L"appareil"                         ? VolumePart::Device
                   : state == L"muet" || state == L"muet-appui" ? VolumePart::Mute
                   : state == L"lien"                           ? VolumePart::Mixer
                                                                : VolumePart::None;
    visual.pressed = state == L"muet-appui" ? VolumePart::Mute : VolumePart::None;
    PanelText text;
    return RunPanel(argv[2], kVolumePanelDip, dpi, back,
                    [&](ID2D1DeviceContext* context, const AeroPanelStyle& style) {
                        visual.style = style;
                        PaintVolumePanel(context, visual, text);
                        if (state == L"bulle") {
                            const float u = static_cast<float>(dpi) / 96.0f;
                            const float left = 27.0f - static_cast<float>(
                                                           VolumeBubbleWidthDip(visual.volume));
                            const float top =
                                static_cast<float>(VolumeY(visual.volume)) - 10.0f;
                            D2D1_MATRIX_3X2_F previous;
                            context->GetTransform(&previous);
                            context->SetTransform(D2D1::Matrix3x2F::Translation(
                                                      std::round(left * u), std::round(top * u)) *
                                                  previous);
                            PaintVolumeBubble(context, visual.volume, dpi, text);
                            context->SetTransform(previous);
                        }
                    });
}

// render_preview --calendrier <sortie.png> <ppp> <fond RRVVBB> <hh:mm:ss>
//                [vue 0-3] [mouvement 0-4] [avancement 0-100] : au 31 décembre 2026.
int RunCalendar(int argc, wchar_t** argv) {
    if (argc < 6) {
        return 2;
    }
    const int dpi = static_cast<int>(std::wcstol(argv[3], nullptr, 10));
    const auto back = static_cast<std::uint32_t>(std::wcstoul(argv[4], nullptr, 16));
    const auto option = [&](int i) {
        return argc > i ? static_cast<int>(std::wcstol(argv[i], nullptr, 10)) : 0;
    };
    const CalendarDate today{2026, 12, 31};
    const auto page = [&today](const CalendarModel& model) {
        static constexpr const wchar_t* kMonths[] = {L"janv.", L"févr.", L"mars", L"avr.",
                                                     L"mai",   L"juin",  L"juil.", L"août",
                                                     L"sept.", L"oct.",  L"nov.",  L"déc."};
        CalendarPage result;
        result.view = model.view();
        result.weekdays = {L"lu", L"ma", L"me", L"je", L"ve", L"sa", L"di"};
        const std::wstring origin = std::to_wstring(model.Origin());
        const std::wstring year = std::to_wstring(model.selected().year);
        for (const CalendarCell& cell : model.Cells()) {
            std::wstring label;
            switch (model.view()) {
                case CalendarView::Month:
                    label = std::to_wstring(cell.date.day);
                    result.title = L"décembre " + year;
                    break;
                case CalendarView::Year:
                    label = kMonths[cell.date.month - 1];
                    result.title = year;
                    break;
                case CalendarView::Decade:
                    label = std::to_wstring(cell.date.year);
                    result.title = origin + L"-" + std::to_wstring(model.Origin() + 9);
                    break;
                case CalendarView::Century:
                    label = std::to_wstring(cell.date.year) + L"-\n" +
                            std::to_wstring(cell.date.year + 9);
                    result.title = origin + L"-" + std::to_wstring(model.Origin() + 99);
                    break;
            }
            result.cells.push_back({cell.valid ? label : std::wstring(), cell.outside});
        }
        result.selected = model.SelectedCell();
        result.today = model.view() == CalendarView::Month && model.selected() == today
                           ? result.selected
                           : -1;
        return result;
    };
    CalendarVisual visual;
    if (swscanf_s(argv[5], L"%d:%d:%d", &visual.clock.hour, &visual.clock.minute,
                  &visual.clock.second) != 3) {
        return 2;
    }
    CalendarModel model(today, 0);
    for (int i = 0; i < option(6); ++i) {
        model.ZoomOut();
    }
    visual.date = L"jeudi 31 décembre 2026";
    visual.time = argv[5];
    visual.settings = L"Modifier les paramètres de la date et de l’heure...";
    visual.page = page(model);
    visual.canGoForward = model.Neighbor(1).has_value();
    visual.canGoBack = model.Neighbor(-1).has_value();
    visual.motion = static_cast<CalendarMotion>(std::clamp(option(7), 0, 4));
    if (visual.motion != CalendarMotion::None) {
        CalendarModel other = model;
        if (visual.motion == CalendarMotion::ZoomOut) {
            visual.zoomCell = visual.page.selected;
            other.Choose(model.SelectedCell());
        } else {
            other.Turn(visual.motion == CalendarMotion::Next ? -1 : 1);
        }
        visual.previous = page(other);
        visual.progress = static_cast<float>(option(8)) / 100.0f;
    }
    PanelText text;
    return RunPanel(argv[2], kCalendarPanelDip, dpi, back,
                    [&](ID2D1DeviceContext* context, const AeroPanelStyle& style) {
                        visual.style = style;
                        PaintCalendarPanel(context, visual, text);
                    });
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        return 1;
    }
    int result = 1;
    try {
        const std::wstring mode = argc > 1 ? argv[1] : L"";
        result = mode == L"--menu"    ? RunMenu(argc, argv)
                 : mode == L"--ico"   ? RunIco(argc, argv)
                 : mode == L"--etats" ? RunStates(argc, argv)
                 : mode == L"--apercu" ? RunPeek(argc, argv)
                 : mode == L"--symboles" ? RunSymbols(argc, argv)
                 : mode == L"--masquer" ? RunHideButton(argc, argv)
                 : mode == L"--volume" ? RunVolume(argc, argv)
                 : mode == L"--calendrier" ? RunCalendar(argc, argv)
                                         : Run(argc, argv);
    } catch (...) {
    }
    CoUninitialize();
    return result;
}
