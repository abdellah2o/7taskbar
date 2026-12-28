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
        const auto found = Find(message);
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
                return {true, nullptr, key};
            }
            case TrayOperation::SetVersion:
                if (found != entries_.end()) {
                    found->version = message.version;
                }
                return {};
            case TrayOperation::SetFocus:
                return {};
        }
        return {};
    }

    // Retire les icônes dont la fenêtre n'existe plus.
    template <typename Predicate>
    bool RemoveIf(const Predicate& dead) {
        return std::erase_if(entries_, dead) > 0;
    }

    const std::vector<TrayEntry>& entries() const noexcept { return entries_; }
    void Clear() noexcept { entries_.clear(); }

private:
    bool HasRoom(std::uint32_t window) const {
        const auto same = std::count_if(entries_.begin(), entries_.end(),
                                        [=](const TrayEntry& e) { return e.window == window; });
        return entries_.size() < kMaxTrayIcons &&
               static_cast<std::size_t>(same) < kMaxTrayIconsPerWindow;
    }

    std::vector<TrayEntry>::iterator Find(const TrayMessage& message) {
        const bool byGuid = (message.flags & kTrayHasGuid) != 0;
        return std::find_if(entries_.begin(), entries_.end(), [&](const TrayEntry& e) {
            return byGuid ? e.hasGuid && e.guid == message.guid
                          : e.window == message.window && e.id == message.id;
        });
    }

    static void Update(TrayEntry& entry, const TrayMessage& message) {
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
    }

    std::vector<TrayEntry> entries_;
    std::uint64_t nextKey_ = 1;
};

}  // namespace seventaskbar
