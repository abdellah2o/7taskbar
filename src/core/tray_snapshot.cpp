#include "core/tray_snapshot.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace seventaskbar {
namespace {

// Format, propre à cette machine (entiers petit-boutistes) :
//   u32 signature, u32 version, u32 nombre d'icônes ; puis pour chaque icône :
//   u32 fenêtre, u32 identifiant, u32 options, 16 octets de GUID, u32 message de
//   retour, u32 version du protocole, u32 processus, u64 heure de création,
//   u32 longueur de l'infobulle, u32 largeur, u32 hauteur ; infobulle (UTF-16) ;
//   pixels.
constexpr std::uint32_t kSignature = 0x49423737u;  // « 77BI »
constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kHasGuid = 1;
constexpr std::uint32_t kHidden = 2;

bool ImageFits(std::uint32_t width, std::uint32_t height) noexcept {
    return (width == 0 && height == 0) || (width > 0 && height > 0 &&
                                           width <= kMaxTrayIconPixels &&
                                           height <= kMaxTrayIconPixels);
}

void Append(std::string& data, const void* bytes, std::size_t size) {
    data.append(static_cast<const char*>(bytes), size);
}

template <typename Integer>
void Append(std::string& data, Integer value) {
    Append(data, &value, sizeof(value));
}

// Lecture bornée : après un dépassement, `ok` reste faux.
class Reader {
public:
    explicit Reader(std::string_view data) noexcept : data_(data) {}

    bool Bytes(void* target, std::size_t size) noexcept {
        if (!ok_ || size > data_.size()) {
            ok_ = false;
            return false;
        }
        if (size > 0) {
            std::memcpy(target, data_.data(), size);
            data_.remove_prefix(size);
        }
        return true;
    }

    template <typename Integer>
    Integer Read() noexcept {
        Integer value = 0;
        Bytes(&value, sizeof(value));
        return value;
    }

    bool ok() const noexcept { return ok_; }
    std::size_t left() const noexcept { return data_.size(); }

private:
    std::string_view data_;
    bool ok_ = true;
};

}  // namespace

std::string SerializeTrayIcons(const std::vector<SavedTrayIcon>& icons) {
    static_assert(sizeof(wchar_t) == 2);
    std::string body;
    std::uint32_t count = 0;
    for (const SavedTrayIcon& icon : icons) {
        const TrayEntry& entry = icon.entry;
        if (count == kMaxTrayIcons || entry.window == 0 || icon.process == 0 ||
            entry.tip.size() > kTrayTipChars || !ImageFits(icon.width, icon.height) ||
            icon.pixels.size() != std::size_t{icon.width} * icon.height) {
            continue;
        }
        Append(body, entry.window);
        Append(body, entry.id);
        Append(body, (entry.hasGuid ? kHasGuid : 0u) | (entry.hidden ? kHidden : 0u));
        Append(body, entry.guid.data(), entry.guid.size());
        Append(body, entry.callback);
        Append(body, entry.version);
        Append(body, icon.process);
        Append(body, icon.processStarted);
        Append(body, static_cast<std::uint32_t>(entry.tip.size()));
        Append(body, icon.width);
        Append(body, icon.height);
        Append(body, entry.tip.data(), entry.tip.size() * sizeof(wchar_t));
        Append(body, icon.pixels.data(), icon.pixels.size() * sizeof(std::uint32_t));
        ++count;
    }
    std::string data;
    data.reserve(kTraySnapshotHeaderBytes + body.size());
    Append(data, kSignature);
    Append(data, kVersion);
    Append(data, count);
    return data += body;
}

std::optional<std::vector<SavedTrayIcon>> ParseTrayIcons(std::string_view data) {
    Reader reader(data);
    if (reader.Read<std::uint32_t>() != kSignature ||
        reader.Read<std::uint32_t>() != kVersion) {
        return std::nullopt;
    }
    const auto count = reader.Read<std::uint32_t>();
    if (!reader.ok() || count > kMaxTrayIcons) {
        return std::nullopt;
    }
    std::vector<SavedTrayIcon> icons;
    icons.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        SavedTrayIcon icon;
        TrayEntry& entry = icon.entry;
        entry.window = reader.Read<std::uint32_t>();
        entry.id = reader.Read<std::uint32_t>();
        const auto options = reader.Read<std::uint32_t>();
        reader.Bytes(entry.guid.data(), entry.guid.size());
        entry.callback = reader.Read<std::uint32_t>();
        entry.version = reader.Read<std::uint32_t>();
        icon.process = reader.Read<std::uint32_t>();
        icon.processStarted = reader.Read<std::uint64_t>();
        const auto tipLength = reader.Read<std::uint32_t>();
        icon.width = reader.Read<std::uint32_t>();
        icon.height = reader.Read<std::uint32_t>();
        // Tailles vérifiées avant de réserver la mémoire.
        if (!reader.ok() || entry.window == 0 || icon.process == 0 ||
            (options & ~(kHasGuid | kHidden)) != 0 || tipLength > kTrayTipChars ||
            !ImageFits(icon.width, icon.height)) {
            return std::nullopt;
        }
        const std::size_t pixelCount = std::size_t{icon.width} * icon.height;
        if (reader.left() < tipLength * sizeof(wchar_t) + pixelCount * sizeof(std::uint32_t)) {
            return std::nullopt;
        }
        entry.hasGuid = (options & kHasGuid) != 0;
        entry.hidden = (options & kHidden) != 0;
        if (!IsTrayCallback(entry.callback)) {
            entry.callback = 0;
        }
        entry.tip.resize(tipLength);
        reader.Bytes(entry.tip.data(), tipLength * sizeof(wchar_t));
        // Comme à la réception, l'infobulle s'arrête au premier zéro.
        entry.tip.resize(std::min(entry.tip.find(L'\0'), entry.tip.size()));
        icon.pixels.resize(pixelCount);
        reader.Bytes(icon.pixels.data(), pixelCount * sizeof(std::uint32_t));
        icons.push_back(std::move(icon));
    }
    if (!reader.ok() || reader.left() != 0) {
        return std::nullopt;
    }
    return icons;
}

}  // namespace seventaskbar
