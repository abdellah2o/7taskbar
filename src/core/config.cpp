#include "core/config.h"

#include <algorithm>
#include <filesystem>

#include <nlohmann/json.hpp>

namespace seventaskbar {
namespace {

// L'ordre des clés écrites par l'utilisateur est conservé.
using Json = nlohmann::ordered_json;

// Conversions UTF-8 <-> UTF-16 par la bibliothèque standard.
std::wstring Widen(const std::string& utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())).wstring();
}

std::string Narrow(const std::wstring& wide) {
    const std::u8string utf8 = std::filesystem::path(wide).u8string();
    return {utf8.begin(), utf8.end()};
}

Json ParseObject(std::string_view text) {
    Json root = Json::parse(text.begin(), text.end(), nullptr, /*allow_exceptions=*/false,
                            /*ignore_comments=*/true);
    return root.is_object() ? root : Json(Json::value_t::discarded);
}

void ReadInt(const Json& object, const char* key, int low, int high, int& value) {
    const auto found = object.find(key);
    if (found != object.end() && found->is_number()) {
        const double number = found->get<double>();
        value = static_cast<int>(
            std::clamp(number, static_cast<double>(low), static_cast<double>(high)));
    }
}

void ReadBool(const Json& object, const char* key, bool& value) {
    const auto found = object.find(key);
    if (found != object.end() && found->is_boolean()) {
        value = found->get<bool>();
    }
}

std::wstring ReadString(const Json& object, const char* key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_string() ? Widen(found->get<std::string>())
                                                       : std::wstring();
}

// "#RRGGBB" ; tout le reste (dont "auto") laisse la couleur de Windows.
std::optional<std::uint32_t> ParseColor(const std::string& text) noexcept {
    if (text.size() != 7 || text.front() != '#') {
        return std::nullopt;
    }
    std::uint32_t value = 0;
    for (std::size_t i = 1; i < text.size(); ++i) {
        const char c = text[i];
        const int digit = c >= '0' && c <= '9'   ? c - '0'
                          : c >= 'a' && c <= 'f' ? c - 'a' + 10
                          : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                 : -1;
        if (digit < 0) {
            return std::nullopt;
        }
        value = value * 16 + static_cast<std::uint32_t>(digit);
    }
    return value;
}

Json PinToJson(const Pin& pin) {
    Json object = Json::object();
    const auto add = [&object](const char* key, const std::wstring& value) {
        if (!value.empty()) {
            object[key] = Narrow(value);
        }
    };
    add("name", pin.name);
    add("target", pin.target);
    add("arguments", pin.arguments);
    add("appUserModelId", pin.appUserModelId);
    add("shortcut", pin.shortcut);
    return object;
}

// Toutes les clés de réglage, dans l'ordre du fichier par défaut. Une clé déjà
// présente garde sa place.
void WriteSettings(Json& root, const Config& c) {
    root["barHeight"] = c.barHeight;
    root["iconSize"] = c.iconSize;
    root["startZoneWidth"] = c.startZoneWidth;
    root["startButton"] = c.openShellButton ? "auto" : "orb";
    root["color"] = ColorSetting(c);
    root["backdrop"] = c.blur ? "blur" : "clear";
    root["barOpacity"] = c.barOpacity;
    root["blurRadius"] = c.blurRadius;
    root["labels"] = c.labels;
    root["thumbnails"] = c.thumbnails;
    root["aeroPeek"] = c.aeroPeek;
    root["systemIcons"] = c.systemIcons;
    root["experimentalTrayHost"] = c.experimentalTrayHost;
    // Ancienne clé : Windows décide désormais quelles icônes vont derrière la
    // flèche. Retirée du fichier au prochain enregistrement.
    root.erase("trayVisibleIcons");
}

Json DefaultObject() {
    Json root = Json::object();
    WriteSettings(root, Config{});
    root["pins"] = Json::array();
    return root;
}

}  // namespace

std::optional<Config> ParseConfig(std::string_view utf8) noexcept {
    try {
        const Json root = ParseObject(utf8);
        if (root.is_discarded()) {
            return std::nullopt;
        }
        Config config;
        ReadInt(root, "barHeight", 30, 80, config.barHeight);
        ReadInt(root, "iconSize", 16, 48, config.iconSize);
        ReadInt(root, "startZoneWidth", 0, 200, config.startZoneWidth);
        const auto startButton = root.find("startButton");
        if (startButton != root.end() && startButton->is_string()) {
            const std::string kind = startButton->get<std::string>();
            if (kind == "auto" || kind == "orb") {
                config.openShellButton = kind == "auto";
            }
        }
        const auto backdrop = root.find("backdrop");
        if (backdrop != root.end() && backdrop->is_string()) {
            const std::string kind = backdrop->get<std::string>();
            if (kind == "blur" || kind == "clear") {
                config.blur = kind == "blur";
            }
        }
        ReadInt(root, "barOpacity", 0, 100, config.barOpacity);
        ReadInt(root, "blurRadius", 0, 64, config.blurRadius);
        ReadBool(root, "labels", config.labels);
        ReadBool(root, "thumbnails", config.thumbnails);
        ReadBool(root, "aeroPeek", config.aeroPeek);
        ReadBool(root, "systemIcons", config.systemIcons);
        ReadBool(root, "experimentalTrayHost", config.experimentalTrayHost);
        const auto color = root.find("color");
        if (color != root.end() && color->is_string()) {
            const std::string text = color->get<std::string>();
            config.openShellColor = text == "openshell";
            config.color = ParseColor(text);
        }
        const auto pins = root.find("pins");
        if (pins != root.end() && pins->is_array()) {
            for (const Json& item : *pins) {
                if (!item.is_object()) {
                    continue;
                }
                Pin pin{ReadString(item, "name"), ReadString(item, "target"),
                        ReadString(item, "arguments"), ReadString(item, "appUserModelId"),
                        ReadString(item, "shortcut")};
                if (pin.launchable()) {
                    config.pins.push_back(std::move(pin));
                }
            }
        }
        return config;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::string> ReplacePins(std::string_view existing,
                                       const std::vector<Pin>& pins) noexcept {
    try {
        Json root = existing.empty() ? DefaultObject() : ParseObject(existing);
        if (root.is_discarded()) {
            return std::nullopt;
        }
        Json array = Json::array();
        for (const Pin& pin : pins) {
            array.push_back(PinToJson(pin));
        }
        root["pins"] = std::move(array);
        return root.dump(2) + "\n";
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::string> ReplaceSettings(std::string_view existing,
                                           const Config& settings) noexcept {
    try {
        Json root = existing.empty() ? DefaultObject() : ParseObject(existing);
        if (root.is_discarded()) {
            return std::nullopt;
        }
        WriteSettings(root, settings);
        return root.dump(2) + "\n";
    } catch (...) {
        return std::nullopt;
    }
}

std::string ColorSetting(const Config& config) {
    if (config.openShellColor) {
        return "openshell";
    }
    if (!config.color) {
        return "auto";
    }
    static constexpr char kDigits[] = "0123456789ABCDEF";
    std::string text = "#";
    for (int shift = 20; shift >= 0; shift -= 4) {
        text += kDigits[(*config.color >> shift) & 0xFu];
    }
    return text;
}

std::string DefaultConfigText() { return DefaultObject().dump(2) + "\n"; }

}  // namespace seventaskbar
