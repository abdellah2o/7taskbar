#include "ui/button_list.h"

#include <algorithm>
#include <utility>

#include "shell/apps.h"

namespace seventaskbar {
namespace {

constexpr float kHoverFadeInMs = 120.0f;
constexpr float kHoverFadeOutMs = 320.0f;
// Épingle non lancée : ses deux filets apparaissent et s'effacent presque
// aussitôt, comme sous Windows 7.
constexpr float kPinHoverFadeInMs = 40.0f;
constexpr float kPinHoverFadeOutMs = 60.0f;
constexpr float kOpenMs = 160.0f;
constexpr float kCloseMs = 140.0f;
constexpr float kSlideTauMs = 55.0f;

bool SameModel(const Button& a, const Button& b) {
    return a.id == b.id && a.windows == b.windows && a.pin == b.pin;
}

AppId ToAppId(const WindowIdentity& identity) {
    return {identity.appUserModelId, identity.executablePath};
}

}  // namespace

std::vector<Button> ButtonList::LiveModels() const {
    std::vector<Button> models;
    for (const BarButton& button : buttons_) {
        if (!button.closing) {
            models.push_back(button.model);
        }
    }
    return models;
}

void ButtonList::Adopt(std::vector<Button> models, bool animate) {
    std::vector<BarButton> next;
    next.reserve(models.size());
    for (Button& model : models) {
        const auto known = std::find_if(
            buttons_.begin(), buttons_.end(), [&model](const BarButton& b) {
                return !b.closing && b.model.id == model.id;
            });
        if (known != buttons_.end()) {
            BarButton button = *known;
            if (button.model.pin != model.pin) {
                // L'icône d'une épingle et celle d'une fenêtre diffèrent.
                button.sourceIcon = nullptr;
                if (model.pin) {
                    button.iconFromPin = false;
                }
            }
            button.model = std::move(model);
            next.push_back(std::move(button));
        } else {
            BarButton button;
            button.model = std::move(model);
            if (animate) {
                button.presence.value = 0.0f;
            }
            next.push_back(std::move(button));
        }
    }
    // Les boutons disparus s'effacent à leur ancienne place.
    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        const std::uint64_t id = buttons_[i].model.id;
        const bool kept =
            !buttons_[i].closing &&
            std::any_of(next.begin(), next.end(), [id](const BarButton& b) {
                return !b.closing && b.model.id == id;
            });
        if (!kept && animate) {
            BarButton ghost = buttons_[i];
            ghost.closing = true;
            ghost.presence.target = 0.0f;
            ghost.hover = {};
            ghost.attentionSince.reset();
            next.insert(next.begin() + static_cast<std::ptrdiff_t>(
                                           std::min(i, next.size())),
                        std::move(ghost));
        }
    }
    buttons_ = std::move(next);
}

bool ButtonList::LoadIcon(BarButton& button, int iconSize) {
    // Un bouton épinglé garde l'icône de son application.
    if (button.model.pin) {
        if (button.iconFromPin && button.icon) {
            return false;
        }
        if (IconPtr icon = PinIcon(icons_, *button.model.pin, iconSize)) {
            button.icon = std::move(icon);
            button.iconFromPin = true;
            return true;
        }
    }
    if (button.model.windows.empty()) {
        return false;
    }
    const HWND window = ToWindow(button.model.windows.front());
    const WindowIdentity identity = IdentityOf(window);

    // Applications empaquetées : image du dossier des applications. Les autres :
    // icône de la fenêtre.
    if (!identity.packaged) {
        if (const HICON windowIcon = QueryWindowIcon(window)) {
            if (windowIcon == button.sourceIcon && button.icon) {
                return false;
            }
            if (IconPtr image = icons_.FromIcon(windowIcon)) {
                button.icon = std::move(image);
                button.sourceIcon = windowIcon;
                button.iconFromPin = false;
                return true;
            }
        }
    }
    if (button.icon && !button.iconFromPin) {
        return false;  // on garde ce qu'on a
    }
    IconPtr icon;
    if (!identity.appUserModelId.empty()) {
        icon = icons_.FromShellItem(L"shell:AppsFolder\\" + identity.appUserModelId,
                                    iconSize);
    }
    if (!icon && identity.packaged) {
        icon = icons_.FromIcon(QueryWindowIcon(window));
    }
    if (!icon && !identity.executablePath.empty()) {
        icon = icons_.FromShellItem(identity.executablePath, iconSize);
    }
    if (!icon) {
        return false;
    }
    button.icon = std::move(icon);
    button.iconFromPin = false;
    return true;
}

WindowIdentity ButtonList::IdentityOf(HWND window) {
    const auto found = identities_.find(ToWindowId(window));
    if (found != identities_.end()) {
        return found->second;
    }
    WindowIdentity identity = IdentifyWindow(window);
    identities_.emplace(ToWindowId(window), identity);
    return identity;
}

std::vector<AppWindow> ButtonList::Identify(const std::vector<HWND>& windows,
                                            std::vector<Button>& models) {
    std::vector<AppWindow> result;
    result.reserve(windows.size());
    for (const HWND window : windows) {
        const WindowId id = ToWindowId(window);
        const auto found = identities_.find(id);
        // Certaines fenêtres ne sont identifiables qu'après leur apparition.
        if (found != identities_.end() && ToAppId(found->second).empty()) {
            identities_.erase(found);
            if (!ToAppId(IdentityOf(window)).empty()) {
                DetachWindow(models, id);
            }
        }
        result.push_back({id, ToAppId(IdentityOf(window))});
    }
    std::erase_if(identities_, [&windows](const auto& entry) {
        return std::find(windows.begin(), windows.end(), ToWindow(entry.first)) ==
               windows.end();
    });
    return result;
}

bool ButtonList::Refresh(int iconSize) {
    const std::vector<HWND> windows = enumerator_.TaskbarWindows();
    std::vector<Button> models = LiveModels();
    const std::vector<Button> before = models;
    const std::vector<AppWindow> present = Identify(windows, models);
    SyncButtons(models, present, nextId_);

    bool changed = !std::equal(before.begin(), before.end(), models.begin(),
                               models.end(), SameModel);
    if (changed) {
        Adopt(std::move(models), populated_);
    }
    populated_ = true;
    for (BarButton& button : buttons_) {
        std::erase_if(button.flashing, [&button](WindowId id) {
            return std::find(button.model.windows.begin(), button.model.windows.end(),
                             id) == button.model.windows.end();
        });
        if (button.flashing.empty() && button.attentionSince) {
            button.attentionSince.reset();
            changed = true;
        }
        if (!button.icon && !button.closing) {
            changed = LoadIcon(button, iconSize) || changed;
        }
    }
    return changed;
}

bool ButtonList::RefreshIcon(HWND window, int iconSize) {
    const WindowId id = ToWindowId(window);
    for (BarButton& button : buttons_) {
        if (!button.closing && !button.model.pin && !button.model.windows.empty() &&
            button.model.windows.front() == id) {
            return LoadIcon(button, iconSize);
        }
    }
    return false;
}

bool ButtonList::RefreshTitles() {
    bool changed = false;
    for (BarButton& button : buttons_) {
        if (button.closing) {
            continue;
        }
        std::wstring title;
        if (!button.model.windows.empty()) {
            // La fenêtre active du groupe, sinon la première.
            WindowId shown = button.model.windows.front();
            if (std::find(button.model.windows.begin(), button.model.windows.end(),
                          ToWindowId(activeWindow_)) != button.model.windows.end()) {
                shown = ToWindowId(activeWindow_);
            }
            // Sans message envoyé : une application bloquée ne bloque pas.
            wchar_t text[200] = {};
            const int length = InternalGetWindowText(ToWindow(shown), text,
                                                     static_cast<int>(std::size(text)));
            title.assign(text, static_cast<std::size_t>(std::max(0, length)));
        }
        if (title != button.title) {
            button.title = std::move(title);
            changed = true;
        }
    }
    return changed;
}

void ButtonList::ReloadIcons(int iconSize) {
    for (BarButton& button : buttons_) {
        button.icon.reset();
        button.sourceIcon = nullptr;
        button.iconFromPin = false;
        LoadIcon(button, iconSize);
    }
}

void ButtonList::SetPins(const std::vector<Pin>& pins, int iconSize) {
    std::vector<Button> models = LiveModels();
    ApplyPinsFirst(models, pins, nextId_);
    Adopt(std::move(models), populated_);
    for (BarButton& button : buttons_) {
        if (!button.closing && (!button.icon || (button.model.pin && !button.iconFromPin))) {
            LoadIcon(button, iconSize);
        }
    }
}

std::vector<Pin> ButtonList::Pins() const { return PinsInOrder(LiveModels()); }

std::vector<Pin> ButtonList::TogglePin(std::uint64_t id, int iconSize) {
    std::vector<Button> models = LiveModels();
    const auto target = std::find_if(models.begin(), models.end(),
                                     [id](const Button& b) { return b.id == id; });
    if (target != models.end()) {
        if (target->pin) {
            target->pin.reset();
            if (target->windows.empty()) {
                models.erase(target);
            }
        } else if (!target->windows.empty()) {
            Pin pin = PinFromWindow(IdentityOf(ToWindow(target->windows.front())));
            if (pin.launchable()) {
                target->pin = std::move(pin);
            }
        }
        // Nouvelle épingle : dernière des épingles. Épingle retirée d'une appli
        // ouverte : première des autres.
        PinnedFirst(models);
        Adopt(std::move(models), true);
        if (BarButton* button = Find(id)) {
            LoadIcon(*button, iconSize);
        }
    }
    return Pins();
}

BarButton* ButtonList::Find(std::uint64_t id) noexcept {
    for (BarButton& button : buttons_) {
        if (!button.closing && button.model.id == id) {
            return &button;
        }
    }
    return nullptr;
}

bool ButtonList::UpdateActive(HWND foreground) noexcept {
    HWND active = nullptr;
    try {
        std::vector<HWND> windows;
        for (const BarButton& button : buttons_) {
            if (!button.closing) {
                for (const WindowId id : button.model.windows) {
                    windows.push_back(ToWindow(id));
                }
            }
        }
        active = ActiveTaskWindow(foreground, windows);
    } catch (...) {
        return false;
    }
    bool changed = active != activeWindow_;
    activeWindow_ = active;
    // Activer la fenêtre met fin à sa demande d'attention.
    for (BarButton& button : buttons_) {
        std::erase(button.flashing, ToWindowId(active));
        if (button.flashing.empty() && button.attentionSince) {
            button.attentionSince.reset();
            changed = true;
        }
    }
    return changed;
}

bool ButtonList::RequestAttention(HWND window,
                                  std::chrono::steady_clock::time_point now) {
    const WindowId id = ToWindowId(window);
    if (window == activeWindow_) {
        return false;
    }
    for (BarButton& button : buttons_) {
        const auto& windows = button.model.windows;
        if (button.closing ||
            std::find(windows.begin(), windows.end(), id) == windows.end()) {
            continue;
        }
        if (std::find(button.flashing.begin(), button.flashing.end(), id) ==
            button.flashing.end()) {
            button.flashing.push_back(id);
        }
        if (!button.attentionSince) {
            button.attentionSince = now;
            return true;
        }
    }
    return false;
}

void ButtonList::SetHover(std::uint64_t id) noexcept {
    for (BarButton& button : buttons_) {
        button.hover.target = !button.closing && button.model.id == id ? 1.0f : 0.0f;
    }
}

void ButtonList::Move(std::size_t from, std::size_t to) { MoveItem(buttons_, from, to); }

FrameNeed ButtonList::Animate(float elapsedMs,
                              std::chrono::steady_clock::time_point now) {
    bool smooth = false;
    bool pulsing = false;
    for (BarButton& button : buttons_) {
        if (button.model.windows.empty() && button.model.pin) {
            button.hover.Step(elapsedMs, kPinHoverFadeInMs, kPinHoverFadeOutMs);
        } else {
            button.hover.Step(elapsedMs, kHoverFadeInMs, kHoverFadeOutMs);
        }
        button.presence.Step(elapsedMs, kOpenMs, kCloseMs);
        button.slide = Decay(button.slide, elapsedMs, kSlideTauMs);
        smooth = smooth || button.hover.moving() || button.presence.moving() ||
                 button.slide != 0.0f;
        if (button.attentionSince) {
            const std::chrono::duration<float, std::milli> since =
                now - *button.attentionSince;
            // Une image de plus à la fin, pour figer l'orange à son maximum.
            pulsing = pulsing || since.count() < kAttentionDurationMs + 50.0f;
        }
    }
    std::erase_if(buttons_, [](const BarButton& b) {
        return b.closing && b.presence.value <= 0.0f;
    });
    return smooth ? FrameNeed::Smooth : pulsing ? FrameNeed::Slow : FrameNeed::None;
}

}  // namespace seventaskbar
