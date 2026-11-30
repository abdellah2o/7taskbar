// Dessine la barre et ses boutons hors écran dans un PNG, pour régler le rendu
// sans toucher à la barre des tâches. Le fond simule un bureau flouté.
//
// Usage : render_preview <sortie.png> [dpi] [RRGGBB | auto] [exe...]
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

#include <cstdio>
#include <cwchar>
#include <memory>
#include <string>
#include <vector>

#include "core/geometry.h"
#include "core/icon_color.h"
#include "core/layout.h"
#include "render/bar_background.h"
#include "render/buttons.h"
#include "render/gradients.h"
#include "render/metrics.h"
#include "render/orb.h"
#include "shell/accent.h"
#include "shell/icons.h"

using Microsoft::WRL::ComPtr;
using namespace seventaskbar;

namespace {

IconPtr SolidIcon(std::uint32_t argb, std::uint64_t id) {
    auto icon = std::make_shared<IconImage>();
    icon->id = id;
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
    PaintBarBackground(context.Get(), static_cast<float>(width), static_cast<float>(height),
                       line, color, 1.0f);
    DrawOrb(context.Get(),
            D2D1::Point2F(static_cast<float>(startZone) * 0.5f,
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
        icons = {SolidIcon(0xFFE8A317u, 1), SolidIcon(0xFF2E9E4Fu, 2),
                 SolidIcon(0xFFC0392Bu, 3), SolidIcon(0xFF8A8A8Au, 4)};
    }
    return Render(argv[1], dpi, color, icons) ? 0 : 1;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        return 1;
    }
    int result = 1;
    try {
        result = Run(argc, argv);
    } catch (...) {
    }
    CoUninitialize();
    return result;
}
