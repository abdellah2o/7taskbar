#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/tray_protocol.h"

namespace seventaskbar {

// Bornes très au-dessus de l'usage courant : une application défectueuse qui
// dépose des icônes sans fin ne doit ni remplir la mémoire, ni prendre la place
// des autres.
inline constexpr std::size_t kMaxTrayIcons = 256;
inline constexpr std::size_t kMaxTrayIconsPerWindow = 64;
// Les icônes sont dessinées sur 16 unités : 80 pixels à 500 %, l'agrandissement
// maximal de Windows. Plus grandes, elles sont réduites à leur arrivée.
inline constexpr std::uint32_t kMaxTrayIconPixels = 80;

struct TrayEntry {
    std::uint64_t key = 0;  // stable tant que l'icône existe, sert à l'affichage
    std::uint32_t window = 0;
    std::uint32_t id = 0;
    bool hasGuid = false;
    std::array<std::uint8_t, 16> guid{};
    std::uint32_t callback = 0;
    std::uint32_t version = 0;
    bool hidden = false;
    std::wstring tip;
};

// Ce qu'un message a changé. `entry` reste valable jusqu'au prochain appel.
struct TrayChange {
    bool changed = false;
    const TrayEntry* entry = nullptr;  // icône ajoutée ou modifiée
    std::uint64_t removed = 0;
};

// Les icônes déposées par les applications, dans l'ordre d'arrivée.
class TrayIconList {
public:
    TrayChange Apply(const TrayMessage& message) {
        const auto found = Find(message.window, message.id,
                                (message.flags & kTrayHasGuid) != 0, message.guid);
        switch (message.operation) {
            case TrayOperation::Add:
                if (found == entries_.end()) {
                    if (!HasRoom(message.window)) {
                        return {};
                    }
                    TrayEntry entry;
                    entry.key = nextKey_++;
                    entry.window = message.window;
                    entry.id = message.id;
                    entry.hasGuid = (message.flags & kTrayHasGuid) != 0;
                    entry.guid = message.guid;
                    Update(entry, message);
                    entries_.push_back(std::move(entry));
                    ++revision_;
                    return {true, &entries_.back(), 0};
                }
                Update(*found, message);
                return {true, &*found, 0};
            case TrayOperation::Modify:
                // Une icône inconnue est ignorée : sans son ajout, on ne sait
                // pas comment lui transmettre les clics.
                if (found == entries_.end()) {
                    return {};
                }
                Update(*found, message);
                return {true, &*found, 0};
            case TrayOperation::Delete: {
                if (found == entries_.end()) {
                    return {};
                }
                const std::uint64_t key = found->key;
                entries_.erase(found);
                ++revision_;
                return {true, nullptr, key};
            }
            case TrayOperation::SetVersion:
                if (found != entries_.end() && found->version != message.version) {
                    found->version = message.version;
                    ++revision_;
                }
                return {};
            case TrayOperation::SetFocus:
                return {};
        }
        return {};
    }

    // Reprend une icône enregistrée, avec les mêmes limites qu'un dépôt. Renvoie
    // sa clé, ou 0 si elle est refusée (plus de place, ou déjà dans la liste).
    std::uint64_t Restore(TrayEntry entry) {
        if (Find(entry.window, entry.id, entry.hasGuid, entry.guid) != entries_.end() ||
            !HasRoom(entry.window)) {
            return 0;
        }
        entry.key = nextKey_++;
        entries_.push_back(std::move(entry));
        ++revision_;
        return entries_.back().key;
    }

    // Retire les icônes dont la fenêtre n'existe plus.
    template <typename Predicate>
    bool RemoveIf(const Predicate& dead) {
        const bool removed = std::erase_if(entries_, dead) > 0;
        revision_ += removed ? 1 : 0;
        return removed;
    }

    const std::vector<TrayEntry>& entries() const noexcept { return entries_; }
    // Change quand une icône arrive, part, se montre, se cache ou change de moyen
    // d'être prévenue ; pas quand seule son infobulle change.
    std::uint64_t revision() const noexcept { return revision_; }
    void Clear() noexcept { entries_.clear(); }

private:
    bool HasRoom(std::uint32_t window) const {
        const auto same = std::count_if(entries_.begin(), entries_.end(),
                                        [=](const TrayEntry& e) { return e.window == window; });
        return entries_.size() < kMaxTrayIcons &&
               static_cast<std::size_t>(same) < kMaxTrayIconsPerWindow;
    }

    std::vector<TrayEntry>::iterator Find(std::uint32_t window, std::uint32_t id, bool byGuid,
                                          const std::array<std::uint8_t, 16>& guid) {
        return std::find_if(entries_.begin(), entries_.end(), [&](const TrayEntry& e) {
            return byGuid ? e.hasGuid && e.guid == guid : e.window == window && e.id == id;
        });
    }

    void Update(TrayEntry& entry, const TrayMessage& message) {
        const std::uint32_t window = entry.window;
        const std::uint32_t callback = entry.callback;
        const bool hidden = entry.hidden;
        entry.window = message.window;
        if (message.flags & kTrayHasMessage) {
            entry.callback = message.callback;
        }
        if (message.flags & kTrayHasTip) {
            entry.tip = message.tip;
        }
        if ((message.flags & kTrayHasState) && (message.stateMask & kTrayStateHidden)) {
            entry.hidden = (message.state & kTrayStateHidden) != 0;
        }
        if (entry.window != window || entry.callback != callback || entry.hidden != hidden) {
            ++revision_;
        }
    }

    std::vector<TrayEntry> entries_;
    std::uint64_t nextKey_ = 1;
    std::uint64_t revision_ = 0;
};

}  // namespace seventaskbar
