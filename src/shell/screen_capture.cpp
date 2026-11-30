#include "shell/screen_capture.h"

#include <windows.h>

#include <atomic>
#include <cstring>

namespace seventaskbar {

std::optional<WallpaperStrip> CaptureScreen(const Rect& area) noexcept {
    // Identifiants à part de ceux du fond d'écran, qui partagent les caches.
    static std::atomic<std::uint64_t> nextId{0x4000000000000000ull};
    const int width = area.right - area.left;
    const int height = area.bottom - area.top;
    if (width <= 0 || height <= 0) {
        return std::nullopt;
    }
    HDC screen = GetDC(nullptr);
    if (!screen) {
        return std::nullopt;
    }
    std::optional<WallpaperStrip> result;
    HDC memory = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;  // de haut en bas
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap =
        memory ? CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (bitmap && bits) {
        const HGDIOBJ previous = SelectObject(memory, bitmap);
        if (BitBlt(memory, 0, 0, width, height, screen, area.left, area.top,
                   SRCCOPY | CAPTUREBLT)) {
            GdiFlush();
            try {
                WallpaperStrip strip;
                strip.area = area;
                strip.pixels.resize(static_cast<std::size_t>(width) * height * 4);
                std::memcpy(strip.pixels.data(), bits, strip.pixels.size());
                // L'écran est opaque ; GDI laisse l'alpha indéfini.
                for (std::size_t i = 3; i < strip.pixels.size(); i += 4) {
                    strip.pixels[i] = 0xFF;
                }
                strip.id = nextId++;
                result = std::move(strip);
            } catch (...) {
            }
        }
        SelectObject(memory, previous);
    }
    if (bitmap) {
        DeleteObject(bitmap);
    }
    if (memory) {
        DeleteDC(memory);
    }
    ReleaseDC(nullptr, screen);
    return result;
}

}  // namespace seventaskbar
