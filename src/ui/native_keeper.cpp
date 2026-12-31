#include "ui/native_keeper.h"

#include <shellapi.h>
#include <shobjidl.h>
#include <propsys.h>
#include <propvarutil.h>

#include <propkey.h>
#include <wrl/client.h>

#include <utility>

#include "app_ids.h"
#include "render/app_icon.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

constexpr UINT_PTR kFlashTimerId = 1;
// Windows crée le bouton après coup : la demande est répétée une fois, au cas où la
// première soit arrivée avant lui. Il rentre sa barre au plus tôt après 500 ms.
constexpr UINT kFlashAgainMs = 200;
constexpr UINT_PTR kReleaseTimerId = 2;
constexpr UINT kReleaseMs = 400;
constexpr UINT kClickedMessage = WM_APP + 1;

constexpr wchar_t kTitle[] = L"Masquer la barre de Windows";

void SetText(IPropertyStore* store, const PROPERTYKEY& key, const wchar_t* text) noexcept {
    PROPVARIANT value;
    if (SUCCEEDED(InitPropVariantFromString(text, &value))) {
        store->SetValue(key, value);
        PropVariantClear(&value);
    }
}

// Un bouton à part, même si la fenêtre des paramètres est ouverte, à son nom, et qui ne
// s'épingle pas. L'identifiant vient en dernier : il rend le reste définitif.
void DescribeButton(HWND window) noexcept {
    ComPtr<IPropertyStore> store;
    wchar_t program[MAX_PATH + 2] = L"\"";
    if (FAILED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&store)))) {
        return;
    }
    PROPVARIANT prevent;
    if (SUCCEEDED(InitPropVariantFromBoolean(TRUE, &prevent))) {
        store->SetValue(PKEY_AppUserModel_PreventPinning, prevent);
    }
    // Windows ne lit le nom que s'il y a aussi une commande.
    const DWORD length = GetModuleFileNameW(nullptr, program + 1, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        program[length + 1] = L'"';
        SetText(store.Get(), PKEY_AppUserModel_RelaunchCommand, program);
        SetText(store.Get(), PKEY_AppUserModel_RelaunchDisplayNameResource, kTitle);
    }
    SetText(store.Get(), PKEY_AppUserModel_ID, L"7taskbar.NativeKeeper");
    store->Commit();
}

}  // namespace

NativeKeeper::~NativeKeeper() {
    if (window_) {
        SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
        DestroyWindow(window_);
    }
    for (const HICON icon : {bigIcon_, smallIcon_}) {
        if (icon) {
            DestroyIcon(icon);
        }
    }
}

bool NativeKeeper::Create(HINSTANCE instance, std::function<void()> clicked) noexcept {
    clicked_ = std::move(clicked);
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &NativeKeeper::WindowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kNativeKeeperClass;
    RegisterClassExW(&windowClass);
    // Transparente et hors de l'écran : seul son bouton se voit.
    window_ = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                              kNativeKeeperClass, kTitle, WS_POPUP,
                              -200, -200, 10, 10, nullptr, nullptr, instance, this);
    if (!window_) {
        return false;
    }
    SetLayeredWindowAttributes(window_, 0, 0, LWA_ALPHA);
    SetPropW(window_, kNotTaskProperty, reinterpret_cast<HANDLE>(1));
    DescribeButton(window_);
    const UINT dpi = GetDpiForWindow(window_);
    bigIcon_ = CreateAppIcon(GetSystemMetricsForDpi(SM_CXICON, dpi), AppIconKind::HideNative);
    smallIcon_ =
        CreateAppIcon(GetSystemMetricsForDpi(SM_CXSMICON, dpi), AppIconKind::HideNative);
    if (bigIcon_) {
        SendMessageW(window_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(bigIcon_));
    }
    if (smallIcon_) {
        SendMessageW(window_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon_));
    }
    return true;
}

void NativeKeeper::Flash(DWORD flags) noexcept {
    FLASHWINFO info{};
    info.cbSize = sizeof(info);
    info.hwnd = window_;
    info.dwFlags = flags;
    info.uCount = flags == FLASHW_STOP ? 0 : 1;
    FlashWindowEx(&info);
}

void NativeKeeper::Drop() noexcept {
    if (!holding_) {
        return;
    }
    holding_ = releasing_ = false;
    KillTimer(window_, kFlashTimerId);
    KillTimer(window_, kReleaseTimerId);
    Flash(FLASHW_STOP);
    ShowWindow(window_, SW_HIDE);
}

void NativeKeeper::Hold(bool hold) noexcept {
    if (!window_ || hold == (holding_ && !releasing_)) {
        return;
    }
    if (!hold) {
        releasing_ = true;
        SetTimer(window_, kReleaseTimerId, kReleaseMs, nullptr);
        return;
    }
    if (std::exchange(releasing_, false)) {
        KillTimer(window_, kReleaseTimerId);
    }
    if (!std::exchange(holding_, true)) {
        SetWindowPos(window_, HWND_BOTTOM, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        Flash(FLASHW_TRAY);
        SetTimer(window_, kFlashTimerId, kFlashAgainMs, nullptr);
    }
}

LRESULT CALLBACK NativeKeeper::WindowProc(HWND window, UINT message, WPARAM wParam,
                                          LPARAM lParam) noexcept {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<NativeKeeper*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<NativeKeeper*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->HandleMessage(message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT NativeKeeper::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    switch (message) {
        case WM_TIMER:
            if (wParam == kReleaseTimerId) {
                if (((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000) ==
                    0) {  // sinon, un clic est en cours : au prochain tour
                    Drop();
                }
                return 0;
            }
            KillTimer(window_, kFlashTimerId);
            if (holding_) {
                Flash(FLASHW_TRAY);
            }
            return 0;
        // Clic sur le bouton, ou « Fermer » dans son menu. Traité après le changement de
        // premier plan en cours.
        case WM_ACTIVATE:
            if (LOWORD(wParam) != WA_INACTIVE && holding_) {
                PostMessageW(window_, kClickedMessage, 0, 0);
            }
            return 0;
        case WM_CLOSE:
            PostMessageW(window_, kClickedMessage, 0, 0);
            return 0;
        case kClickedMessage:
            if (holding_ && clicked_) {
                try {
                    clicked_();
                } catch (...) {
                }
            }
            return 0;
        case WM_NCDESTROY: {
            const HWND window = window_;
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            RemovePropW(window, kNotTaskProperty);
            window_ = nullptr;
            return DefWindowProcW(window, message, wParam, lParam);
        }
        default:
            break;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

}  // namespace seventaskbar
