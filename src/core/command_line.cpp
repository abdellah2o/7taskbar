#include "core/command_line.h"

#include <limits>

namespace seventaskbar {

std::optional<std::uint32_t> ParseProcessId(std::wstring_view text) noexcept {
    std::uint64_t value = 0;
    for (const wchar_t c : text) {
        if (c < L'0' || c > L'9') {
            return std::nullopt;
        }
        value = value * 10 + static_cast<std::uint64_t>(c - L'0');
        if (value > std::numeric_limits<std::uint32_t>::max()) {
            return std::nullopt;
        }
    }
    if (value == 0) {
        return std::nullopt;  // dont le texte vide
    }
    return static_cast<std::uint32_t>(value);
}

CommandLine ParseCommandLine(std::span<const std::wstring_view> args) noexcept {
    if (args.empty()) {
        return {Command::Run};
    }
    if (args.size() == 1 && args[0] == L"--restore") {
        return {Command::Restore};
    }
    if (args.size() == 1 && args[0] == L"--enable-startup") {
        return {Command::EnableStartup};
    }
    if (args.size() == 1 && args[0] == L"--disable-startup") {
        return {Command::DisableStartup};
    }
    if (args.size() == 1 && args[0] == L"--settings") {
        return {Command::Settings};
    }
    return {Command::Invalid};
}

}  // namespace seventaskbar
