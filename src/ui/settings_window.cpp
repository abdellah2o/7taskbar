#include "ui/settings_window.h"

#include <commctrl.h>
#include <commdlg.h>

#include <string>

#include "core/geometry.h"
#include "render/app_icon.h"
#include "shell/startup.h"

namespace seventaskbar {
namespace {

constexpr wchar_t kSettingsWindowClass[] = L"7taskbar.Settings";

// Identifiants des contrôles. IDOK et IDCANCEL : Entrée et Échap.
enum Control : int {
    kBarHeight = 100,
    kIconSize,
    kStartZone,
    kStartButton,
    kLabels,
    kBackdrop,
    kBlurRadius,
    kBarOpacity,
    kColor,
    kPickColor,
    kSwatch,
    kThumbnails,
    kAeroPeek,
    kSystemIcons,
    kTrayHost,
    kTrayVisible,
    kStartup,
    kApply,
    kValueOffset = 100,  // étiquette de valeur d'un curseur : id + 100
};

// Choix des listes déroulantes, dans l'ordre des index.
constexpr const wchar_t* kStartButtonChoices[] = {
    L"Image du bouton d'Open-Shell (sinon orbe « 7 »)", L"Orbe « 7 » de 7taskbar"};
constexpr const wchar_t* kBackdropChoices[] = {
    L"Flou (fond d'écran et fenêtres dessous)", L"Transparent net"};
constexpr const wchar_t* kColorChoices[] = {
    L"Couleur de Windows", L"Couleur du menu d'Open-Shell", L"Couleur personnalisée"};

// Dimensions, en unités indépendantes du DPI.
constexpr int kMargin = 12;
constexpr int kRow = 30;
constexpr int kLabelWidth = 170;
constexpr int kControlWidth = 250;
constexpr int kValueWidth = 40;
constexpr int kGroupTop = 22;
constexpr int kButtonWidth = 88;
constexpr int kButtonHeight = 26;

SettingsWindow* g_current = nullptr;  // la fenêtre ouverte, s'il y en a une

std::uint32_t RgbToColorRef(std::uint32_t rgb) noexcept {
    return ((rgb & 0xFFu) << 16) | (rgb & 0xFF00u) | ((rgb >> 16) & 0xFFu);
}

}  // namespace

SettingsWindow::~SettingsWindow() {
    if (window_) {
        DestroyWindow(window_);
    }
}

bool SettingsWindow::PreTranslate(MSG* message) noexcept {
    return g_current && g_current->window_ && IsDialogMessageW(g_current->window_, message);
}

void SettingsWindow::Show(HINSTANCE instance, const Config& current, Apply apply) noexcept {
    if (window_) {
        ShowWindow(window_, SW_RESTORE);
        SetForegroundWindow(window_);
        return;
    }
    try {
        base_ = current;
        apply_ = std::move(apply);
    } catch (...) {
        return;
    }
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &SettingsWindow::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = kSettingsWindowClass;
    RegisterClassExW(&windowClass);
    window_ = CreateWindowExW(WS_EX_CONTROLPARENT, kSettingsWindowClass,
                              L"Paramètres de 7taskbar",
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                              CW_USEDEFAULT, CW_USEDEFAULT, 400, 400, nullptr, nullptr,
                              instance, this);
    if (!window_) {
        return;
    }
    g_current = this;
    // Icône dessinée par code (orbe « 7 » et engrenage), aux tailles du système.
    const UINT dpi = GetDpiForWindow(window_);
    bigIcon_ = CreateSettingsIcon(GetSystemMetricsForDpi(SM_CXICON, dpi));
    smallIcon_ = CreateSettingsIcon(GetSystemMetricsForDpi(SM_CXSMICON, dpi));
    if (bigIcon_) {
        SendMessageW(window_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(bigIcon_));
    }
    if (smallIcon_) {
        SendMessageW(window_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon_));
    }
    CreateControls();
    Load(current);
    ShowWindow(window_, SW_SHOWNORMAL);
    SetForegroundWindow(window_);
}

void SettingsWindow::CreateControls() noexcept {
    const int dpi = static_cast<int>(GetDpiForWindow(window_));
    const auto px = [dpi](int dip) { return ScaleDip(dip, dpi); };
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0,
                                   static_cast<UINT>(dpi))) {
        font_ = CreateFontIndirectW(&metrics.lfMessageFont);
    }
    const HINSTANCE instance =
        reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(window_, GWLP_HINSTANCE));
    const auto make = [&](const wchar_t* type, const wchar_t* text, DWORD style, int x, int y,
                          int width, int height, int id) {
        const HWND control = CreateWindowExW(
            0, type, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(width), px(height),
            window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        if (control && font_) {
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
        }
        return control;
    };
    const int groupWidth = kLabelWidth + kControlWidth + kValueWidth + 3 * kMargin;
    int y = kMargin;
    const auto group = [&](const wchar_t* title, int rows) {
        make(WC_BUTTONW, title, BS_GROUPBOX, kMargin, y, groupWidth,
             kGroupTop + rows * kRow + kMargin / 2, 0);
        y += kGroupTop;
    };
    const auto label = [&](const wchar_t* text) {
        make(WC_STATICW, text, SS_LEFT, 2 * kMargin, y + 5, kLabelWidth, 20, 0);
    };
    const int controlX = 2 * kMargin + kLabelWidth;
    const auto slider = [&](const wchar_t* text, int id, int low, int high) {
        label(text);
        const HWND bar = make(TRACKBAR_CLASSW, L"", WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
                              controlX - 6, y + 2, kControlWidth + 12, 24, id);
        SendMessageW(bar, TBM_SETRANGE, TRUE, MAKELPARAM(low, high));
        SendMessageW(bar, TBM_SETPAGESIZE, 0, (high - low) / 10 > 0 ? (high - low) / 10 : 1);
        make(WC_STATICW, L"", SS_RIGHT, controlX + kControlWidth + 6, y + 5, kValueWidth - 6,
             20, id + kValueOffset);
        y += kRow;
    };
    const auto combo = [&](const wchar_t* text, int id, const wchar_t* const* choices,
                           int count, int width) {
        label(text);
        const HWND box = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                              controlX, y + 1, width, 200, id);
        for (int i = 0; i < count; ++i) {
            SendMessageW(box, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choices[i]));
        }
        y += kRow;
    };
    const auto check = [&](const wchar_t* text, int id) {
        make(WC_BUTTONW, text, WS_TABSTOP | BS_AUTOCHECKBOX, 2 * kMargin, y + 3,
             groupWidth - 2 * kMargin, 22, id);
        y += kRow;
    };

    group(L"Barre", 5);
    slider(L"Hauteur de la barre", kBarHeight, 30, 80);
    slider(L"Taille des icônes", kIconSize, 16, 48);
    slider(L"Zone du bouton Démarrer", kStartZone, 0, 200);
    combo(L"Bouton Démarrer", kStartButton, kStartButtonChoices, 2, kControlWidth + kValueWidth);
    check(L"Afficher le titre des fenêtres à côté des icônes", kLabels);
    y += kMargin;

    group(L"Apparence", 4);
    combo(L"Fond", kBackdrop, kBackdropChoices, 2, kControlWidth + kValueWidth);
    slider(L"Intensité du flou", kBlurRadius, 0, 64);
    slider(L"Opacité du verre", kBarOpacity, 0, 100);
    label(L"Couleur");
    {
        const HWND box = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                              controlX, y + 1, kControlWidth - 112, 200, kColor);
        for (const wchar_t* choice : kColorChoices) {
            SendMessageW(box, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choice));
        }
        make(WC_BUTTONW, L"Choisir…", WS_TABSTOP | BS_PUSHBUTTON,
             controlX + kControlWidth - 104, y, 76, 24, kPickColor);
        make(WC_STATICW, L"", SS_SUNKEN, controlX + kControlWidth - 20, y + 2,
             kValueWidth + 20, 20, kSwatch);
        y += kRow;
    }
    y += kMargin;

    group(L"Fonctions", 5);
    check(L"Miniatures des fenêtres au survol des boutons", kThumbnails);
    check(L"Aperçu au survol d'une miniature ou du bouton « Afficher le bureau »", kAeroPeek);
    check(L"Indicateurs son, réseau et batterie", kSystemIcons);
    check(L"Icônes de notification des applications (expérimental)", kTrayHost);
    slider(L"Icônes visibles", kTrayVisible, 0, 20);
    y += kMargin;

    // Hors de config.json : l'entrée de démarrage de Windows elle-même.
    group(L"Démarrage", 1);
    check(L"Lancer 7taskbar à l'ouverture de session Windows", kStartup);
    y += kMargin;

    // OK, Annuler, Appliquer, alignés à droite.
    const int right = kMargin + groupWidth;
    make(WC_BUTTONW, L"OK", WS_TABSTOP | BS_DEFPUSHBUTTON,
         right - 3 * kButtonWidth - 2 * 8, y, kButtonWidth, kButtonHeight, IDOK);
    make(WC_BUTTONW, L"Annuler", WS_TABSTOP | BS_PUSHBUTTON, right - 2 * kButtonWidth - 8, y,
         kButtonWidth, kButtonHeight, IDCANCEL);
    make(WC_BUTTONW, L"Appliquer", WS_TABSTOP | BS_PUSHBUTTON, right - kButtonWidth, y,
         kButtonWidth, kButtonHeight, kApply);
    y += kButtonHeight + kMargin;

    // Taille de la fenêtre d'après son contenu, centrée sur l'écran de travail.
    RECT frame{0, 0, px(right + kMargin), px(y)};
    AdjustWindowRectExForDpi(&frame, static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_STYLE)),
                             FALSE, WS_EX_CONTROLPARENT, static_cast<UINT>(dpi));
    const int width = frame.right - frame.left;
    const int height = frame.bottom - frame.top;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    SetWindowPos(window_, nullptr, work.left + (work.right - work.left - width) / 2,
                 work.top + (work.bottom - work.top - height) / 2, width, height,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

void SettingsWindow::Load(const Config& config) noexcept {
    loading_ = true;
    const auto setSlider = [this](int id, int value) {
        SendMessageW(Item(id), TBM_SETPOS, TRUE, value);
        UpdateValue(id);
    };
    setSlider(kBarHeight, config.barHeight);
    setSlider(kIconSize, config.iconSize);
    setSlider(kStartZone, config.startZoneWidth);
    setSlider(kBlurRadius, config.blurRadius);
    setSlider(kBarOpacity, config.barOpacity);
    setSlider(kTrayVisible, config.trayVisibleIcons);
    SendMessageW(Item(kStartButton), CB_SETCURSEL, config.openShellButton ? 0 : 1, 0);
    SendMessageW(Item(kBackdrop), CB_SETCURSEL, config.blur ? 0 : 1, 0);
    SendMessageW(Item(kColor), CB_SETCURSEL,
                 config.openShellColor ? 1 : config.color ? 2 : 0, 0);
    if (config.color) {
        customColor_ = *config.color;
    }
    const auto setCheck = [this](int id, bool on) {
        SendMessageW(Item(id), BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    };
    setCheck(kLabels, config.labels);
    setCheck(kThumbnails, config.thumbnails);
    setCheck(kAeroPeek, config.aeroPeek);
    setCheck(kSystemIcons, config.systemIcons);
    setCheck(kTrayHost, config.experimentalTrayHost);
    setCheck(kStartup, startup::IsEnabled());
    loading_ = false;
    UpdateStates();
    SetDirty(false);
}

Config SettingsWindow::Read() const {
    Config config = base_;
    const auto slider = [this](int id) {
        return static_cast<int>(SendMessageW(Item(id), TBM_GETPOS, 0, 0));
    };
    const auto checked = [this](int id) {
        return SendMessageW(Item(id), BM_GETCHECK, 0, 0) == BST_CHECKED;
    };
    const auto choice = [this](int id) {
        return static_cast<int>(SendMessageW(Item(id), CB_GETCURSEL, 0, 0));
    };
    config.barHeight = slider(kBarHeight);
    config.iconSize = slider(kIconSize);
    config.startZoneWidth = slider(kStartZone);
    config.openShellButton = choice(kStartButton) != 1;
    config.labels = checked(kLabels);
    config.blur = choice(kBackdrop) != 1;
    config.blurRadius = slider(kBlurRadius);
    config.barOpacity = slider(kBarOpacity);
    const int color = choice(kColor);
    config.openShellColor = color == 1;
    config.color = color == 2 ? std::optional<std::uint32_t>(customColor_) : std::nullopt;
    config.thumbnails = checked(kThumbnails);
    config.aeroPeek = checked(kAeroPeek);
    config.systemIcons = checked(kSystemIcons);
    config.experimentalTrayHost = checked(kTrayHost);
    config.trayVisibleIcons = slider(kTrayVisible);
    return config;
}

// Les réglages sans effet dans l'état choisi sont grisés.
void SettingsWindow::UpdateStates() noexcept {
    const int color = static_cast<int>(SendMessageW(Item(kColor), CB_GETCURSEL, 0, 0));
    const bool openShell = color == 1;
    const bool blur = SendMessageW(Item(kBackdrop), CB_GETCURSEL, 0, 0) == 0;
    const bool trayHost = SendMessageW(Item(kTrayHost), BM_GETCHECK, 0, 0) == BST_CHECKED;
    const auto enable = [this](int id, bool on) {
        EnableWindow(Item(id), on);
        if (HWND value = Item(id + kValueOffset)) {
            EnableWindow(value, on);
        }
    };
    enable(kBackdrop, !openShell);
    enable(kBlurRadius, !openShell && blur);
    enable(kBarOpacity, !openShell);
    enable(kPickColor, color == 2);
    enable(kTrayVisible, trayHost);
    InvalidateRect(Item(kSwatch), nullptr, TRUE);
}

void SettingsWindow::UpdateValue(int id) noexcept {
    const int value = static_cast<int>(SendMessageW(Item(id), TBM_GETPOS, 0, 0));
    SetWindowTextW(Item(id + kValueOffset), std::to_wstring(value).c_str());
}

void SettingsWindow::SetDirty(bool dirty) noexcept {
    dirty_ = dirty;
    EnableWindow(Item(kApply), dirty);
}

bool SettingsWindow::ApplyNow() noexcept {
    if (!dirty_) {
        return true;
    }
    bool applied = false;
    try {
        const Config config = Read();
        // config.json n'est réécrit que si l'un de ses réglages a changé (pas
        // pour la seule case du démarrage, qui vit dans le registre).
        applied = config == base_ || (apply_ && apply_(config));
        if (applied) {
            base_ = config;
        }
    } catch (...) {
    }
    if (!applied) {
        MessageBoxW(window_,
                    L"Les paramètres n'ont pas été enregistrés : config.json est invalide ou "
                    L"ne peut pas être écrit.",
                    L"7taskbar", MB_ICONWARNING | MB_OK);
        return false;
    }
    // Démarrage avec Windows : seulement s'il change, la case reflétant l'état réel.
    const bool wanted = SendMessageW(Item(kStartup), BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (wanted != startup::IsEnabled() &&
        (!startup::SetEnabled(wanted) || startup::IsEnabled() != wanted)) {
        SendMessageW(Item(kStartup), BM_SETCHECK,
                     startup::IsEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);
        MessageBoxW(window_,
                    L"Le lancement à l'ouverture de session n'a pas pu être modifié.",
                    L"7taskbar", MB_ICONWARNING | MB_OK);
        return false;
    }
    SetDirty(false);
    return true;
}

void SettingsWindow::PickColor() noexcept {
    static COLORREF custom[16] = {};
    CHOOSECOLORW choose{};
    choose.lStructSize = sizeof(choose);
    choose.hwndOwner = window_;
    choose.rgbResult = RgbToColorRef(customColor_);
    choose.lpCustColors = custom;
    choose.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColorW(&choose)) {
        customColor_ = RgbToColorRef(choose.rgbResult);  // même échange d'octets
        UpdateStates();
        SetDirty(true);
    }
}

LRESULT CALLBACK SettingsWindow::WindowProc(HWND window, UINT message, WPARAM wParam,
                                            LPARAM lParam) noexcept {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<SettingsWindow*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    // Après WM_DESTROY, window_ est vidé : les derniers messages vont au système.
    if (!self || !self->window_) {
        return DefWindowProcW(window, message, wParam, lParam);
    }
    return self->HandleMessage(message, wParam, lParam);
}

LRESULT SettingsWindow::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    switch (message) {
        case WM_HSCROLL: {
            const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lParam));
            UpdateValue(id);
            if (!loading_) {
                SetDirty(true);
            }
            return 0;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);
            if (id == IDOK) {
                if (ApplyNow()) {
                    DestroyWindow(window_);
                }
            } else if (id == IDCANCEL) {
                DestroyWindow(window_);
            } else if (id == kApply) {
                ApplyNow();
            } else if (id == kPickColor) {
                PickColor();
            } else if (!loading_ && ((code == CBN_SELCHANGE) || (code == BN_CLICKED))) {
                UpdateStates();
                SetDirty(true);
            }
            return 0;
        }
        case WM_CTLCOLORSTATIC:
            // Pastille de la couleur personnalisée.
            if (GetDlgCtrlID(reinterpret_cast<HWND>(lParam)) == kSwatch) {
                if (swatch_) {
                    DeleteObject(swatch_);
                }
                const bool custom = SendMessageW(Item(kColor), CB_GETCURSEL, 0, 0) == 2;
                swatch_ = CreateSolidBrush(custom ? RgbToColorRef(customColor_)
                                                  : GetSysColor(COLOR_BTNFACE));
                return reinterpret_cast<LRESULT>(swatch_);
            }
            break;
        case WM_CLOSE:
            DestroyWindow(window_);
            return 0;
        case WM_DESTROY:
            if (font_) {
                DeleteObject(font_);
                font_ = nullptr;
            }
            if (swatch_) {
                DeleteObject(swatch_);
                swatch_ = nullptr;
            }
            for (HICON* icon : {&bigIcon_, &smallIcon_}) {
                if (*icon) {
                    DestroyIcon(*icon);
                    *icon = nullptr;
                }
            }
            window_ = nullptr;
            if (g_current == this) {
                g_current = nullptr;
            }
            return 0;
        default:
            break;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

}  // namespace seventaskbar
