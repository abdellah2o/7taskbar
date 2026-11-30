#include "render/glass.h"

namespace seventaskbar {
namespace {

// Déclarations non documentées, absentes du SDK.
constexpr int kWcaAccentPolicy = 19;
constexpr int kAccentDisabled = 0;
constexpr int kAccentEnableBlurBehind = 3;

struct AccentPolicy {
    int state;
    int flags;
    DWORD gradientColor;
    int animationId;
};

struct CompositionAttributeData {
    int attribute;
    void* data;
    SIZE_T size;
};

using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, CompositionAttributeData*);

bool SetAccent(HWND window, int state) noexcept {
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) {
        return false;
    }
    const auto setAttribute = reinterpret_cast<SetWindowCompositionAttributeFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "SetWindowCompositionAttribute")));
    if (!setAttribute) {
        return false;
    }
    AccentPolicy accent{state, 0, 0, 0};
    CompositionAttributeData data{kWcaAccentPolicy, &accent, sizeof(accent)};
    return setAttribute(window, &data) != FALSE;
}

}  // namespace

bool EnableBlurBehind(HWND window) noexcept {
    return SetAccent(window, kAccentEnableBlurBehind);
}

bool DisableBlurBehind(HWND window) noexcept {
    return SetAccent(window, kAccentDisabled);
}

}  // namespace seventaskbar
