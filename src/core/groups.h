#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/pin.h"

// Regroupement des fenêtres en boutons. Les fenêtres sont désignées par un
// entier opaque : rien ici ne dépend de Win32.
namespace seventaskbar {

using WindowId = std::uintptr_t;

// Identité d'une application. L'un ou l'autre champ peut être vide.
struct AppId {
    std::wstring aumid;
    std::wstring path;

    bool empty() const noexcept { return aumid.empty() && path.empty(); }
};

struct AppWindow {
    WindowId id = 0;
    AppId app;
};

struct Button {
    std::uint64_t id = 0;
    std::optional<Pin> pin;
    AppId app;  // identité des fenêtres regroupées, ou celle de l'épingle
    std::vector<WindowId> windows;
};

inline bool EqualsNoCase(std::wstring_view a, std::wstring_view b) noexcept {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](wchar_t x, wchar_t y) {
               return std::towlower(x) == std::towlower(y);
           });
}

// Deux fenêtres vont-elles dans le même bouton ? Par AppUserModelID ; à défaut,
// par chemin de l'exécutable.
inline bool SameWindowApp(const AppId& a, const AppId& b) noexcept {
    if (!a.aumid.empty() || !b.aumid.empty()) {
        return EqualsNoCase(a.aumid, b.aumid);
    }
    return !a.path.empty() && EqualsNoCase(a.path, b.path);
}

inline AppId PinApp(const Pin& pin) { return {pin.appUserModelId, pin.target}; }

// La fenêtre appartient-elle à l'épingle ? Plus souple que SameWindowApp : un
// raccourci porte souvent un identifiant que la fenêtre n'a pas, ou l'inverse.
// Deux identifiants présents et différents restent distincts.
inline bool PinMatches(const Pin& pin, const AppId& window) noexcept {
    if (!pin.appUserModelId.empty() && !window.aumid.empty()) {
        return EqualsNoCase(pin.appUserModelId, window.aumid);
    }
    return !pin.target.empty() && EqualsNoCase(pin.target, window.path);
}

namespace detail {

inline bool Contains(const std::vector<WindowId>& list, WindowId id) noexcept {
    return std::find(list.begin(), list.end(), id) != list.end();
}

inline void DropEmpty(std::vector<Button>& buttons) {
    std::erase_if(buttons,
                  [](const Button& b) { return !b.pin && b.windows.empty(); });
}

// Bouton qui doit recevoir une nouvelle fenêtre, ou buttons.size().
inline std::size_t FindGroup(const std::vector<Button>& buttons, const AppId& app) {
    if (app.empty()) {
        return buttons.size();  // inconnue : un bouton à elle seule
    }
    const auto find = [&buttons](const auto& predicate) {
        return static_cast<std::size_t>(
            std::find_if(buttons.begin(), buttons.end(), predicate) - buttons.begin());
    };
    // D'abord un groupe de la même application, puis une épingle compatible.
    const std::size_t same = find([&app](const Button& b) {
        return !b.windows.empty() && SameWindowApp(b.app, app);
    });
    if (same != buttons.size()) {
        return same;
    }
    return find([&app](const Button& b) { return b.pin && PinMatches(*b.pin, app); });
}

}  // namespace detail

// Met les boutons à jour d'après les fenêtres présentes. L'ordre des boutons ne
// change pas ; les nouveaux vont à la fin.
inline void SyncButtons(std::vector<Button>& buttons, const std::vector<AppWindow>& present,
                        std::uint64_t& nextId) {
    std::vector<WindowId> presentIds;
    presentIds.reserve(present.size());
    for (const AppWindow& window : present) {
        presentIds.push_back(window.id);
    }
    for (Button& button : buttons) {
        std::erase_if(button.windows, [&presentIds](WindowId id) {
            return !detail::Contains(presentIds, id);
        });
        if (button.windows.empty() && button.pin) {
            button.app = PinApp(*button.pin);
        }
    }
    detail::DropEmpty(buttons);

    for (const AppWindow& window : present) {
        const bool known = std::any_of(
            buttons.begin(), buttons.end(), [&window](const Button& b) {
                return detail::Contains(b.windows, window.id);
            });
        if (known) {
            continue;
        }
        const std::size_t index = detail::FindGroup(buttons, window.app);
        if (index == buttons.size()) {
            buttons.push_back({nextId++, std::nullopt, window.app, {window.id}});
        } else {
            Button& button = buttons[index];
            if (button.windows.empty()) {
                button.app = window.app;
            }
            button.windows.push_back(window.id);
        }
    }
}

// Retire une fenêtre de son bouton (son identité vient d'être connue : le
// prochain SyncButtons la reclassera).
inline void DetachWindow(std::vector<Button>& buttons, WindowId id) {
    for (Button& button : buttons) {
        std::erase(button.windows, id);
    }
    detail::DropEmpty(buttons);
}

// Applique la liste des épingles (au démarrage ou après modification du
// fichier). Les boutons épinglés suivent l'ordre de la liste ; les autres
// gardent leur place.
inline void ApplyPins(std::vector<Button>& buttons, const std::vector<Pin>& pins,
                      std::uint64_t& nextId) {
    std::vector<std::optional<Pin>> previous;
    previous.reserve(buttons.size());
    for (Button& button : buttons) {
        previous.push_back(std::move(button.pin));
        button.pin.reset();
    }

    std::vector<std::uint64_t> pinnedIds;
    std::size_t insertAt = 0;  // après le bouton de l'épingle précédente
    for (const Pin& pin : pins) {
        std::size_t match = buttons.size();
        // Un bouton qui portait déjà cette épingle, sinon un groupe compatible.
        for (std::size_t i = 0; i < buttons.size() && match == buttons.size(); ++i) {
            if (!buttons[i].pin && i < previous.size() && previous[i] == pin) {
                match = i;
            }
        }
        for (std::size_t i = 0; i < buttons.size() && match == buttons.size(); ++i) {
            if (!buttons[i].pin && !buttons[i].windows.empty() &&
                PinMatches(pin, buttons[i].app)) {
                match = i;
            }
        }
        if (match == buttons.size()) {
            const auto at = static_cast<std::ptrdiff_t>(insertAt);
            buttons.insert(buttons.begin() + at, {nextId++, pin, PinApp(pin), {}});
            previous.insert(previous.begin() + at, std::nullopt);
            match = insertAt;
        } else {
            buttons[match].pin = pin;
        }
        pinnedIds.push_back(buttons[match].id);
        insertAt = match + 1;
    }

    // Replace les boutons épinglés, dans l'ordre de la liste, sur les positions
    // qu'ils occupent ensemble.
    std::vector<Button> pinned;
    std::vector<std::size_t> slots;
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        if (buttons[i].pin) {
            slots.push_back(i);
        }
    }
    for (const std::uint64_t id : pinnedIds) {
        const auto found = std::find_if(buttons.begin(), buttons.end(),
                                        [id](const Button& b) { return b.id == id; });
        pinned.push_back(*found);
    }
    for (std::size_t i = 0; i < slots.size(); ++i) {
        buttons[slots[i]] = std::move(pinned[i]);
    }
    detail::DropEmpty(buttons);
}

// Les boutons épinglés passent devant tous les autres, chaque groupe gardant son
// ordre. Un bouton qu'on vient d'épingler devient ainsi la dernière épingle, un
// bouton désépinglé encore ouvert le premier des autres. Renvoie true si l'ordre
// a changé.
inline bool PinnedFirst(std::vector<Button>& buttons) {
    const bool sorted = std::is_partitioned(buttons.begin(), buttons.end(),
                                            [](const Button& b) { return b.pin.has_value(); });
    if (!sorted) {
        std::stable_partition(buttons.begin(), buttons.end(),
                              [](const Button& b) { return b.pin.has_value(); });
    }
    return !sorted;
}

// Comme ApplyPins, puis les épingles devant les autres boutons.
inline void ApplyPinsFirst(std::vector<Button>& buttons, const std::vector<Pin>& pins,
                           std::uint64_t& nextId) {
    ApplyPins(buttons, pins, nextId);
    PinnedFirst(buttons);
}

// Glisser-déposer : un bouton reste parmi ceux de sa sorte (épinglés ou non).
// `pinned[i]` dit si le bouton i est épinglé ; renvoie les indices extrêmes que
// le bouton `index` peut occuper.
inline std::pair<std::size_t, std::size_t> SameKindRange(const std::vector<bool>& pinned,
                                                         std::size_t index) {
    std::size_t low = index;
    std::size_t high = index;
    for (std::size_t i = 0; i < pinned.size(); ++i) {
        if (pinned[i] == pinned[index]) {
            low = std::min(low, i);
            high = std::max(high, i);
        }
    }
    return {low, high};
}

// Les épingles dans l'ordre d'affichage.
inline std::vector<Pin> PinsInOrder(const std::vector<Button>& buttons) {
    std::vector<Pin> pins;
    for (const Button& button : buttons) {
        if (button.pin) {
            pins.push_back(*button.pin);
        }
    }
    return pins;
}

// Déplace l'élément `from` à l'index `to`.
template <typename T>
void MoveItem(std::vector<T>& items, std::size_t from, std::size_t to) {
    if (from >= items.size() || to >= items.size() || from == to) {
        return;
    }
    const auto begin = items.begin();
    const auto a = static_cast<std::ptrdiff_t>(from);
    const auto b = static_cast<std::ptrdiff_t>(to);
    if (from < to) {
        std::rotate(begin + a, begin + a + 1, begin + b + 1);
    } else {
        std::rotate(begin + b, begin + a, begin + a + 1);
    }
}

}  // namespace seventaskbar
