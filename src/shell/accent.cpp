#include "shell/accent.h"

#include <windows.h>

#include <dwmapi.h>
#include <roapi.h>
#include <windows.ui.viewmanagement.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

std::optional<std::uint32_t> AccentColor() noexcept {
    namespace View = ABI::Windows::UI::ViewManagement;
    const Microsoft::WRL::Wrappers::HStringReference className(
        RuntimeClass_Windows_UI_ViewManagement_UISettings);
    ComPtr<IInspectable> instance;
    ComPtr<View::IUISettings3> settings;
    ABI::Windows::UI::Color color{};
    if (FAILED(RoActivateInstance(className.Get(), &instance)) ||
        FAILED(instance.As(&settings)) ||
        FAILED(settings->GetColorValue(View::UIColorType_Accent, &color))) {
        return std::nullopt;
    }
    return 0xFF000000u | (static_cast<std::uint32_t>(color.R) << 16) |
           (static_cast<std::uint32_t>(color.G) << 8) | color.B;
}

}  // namespace

std::optional<std::uint32_t> QueryGlassColor() noexcept {
    DWORD color = 0;
    BOOL opaque = FALSE;
    if (SUCCEEDED(DwmGetColorizationColor(&color, &opaque))) {
        return color;
    }
    return AccentColor();
}

}  // namespace seventaskbar
