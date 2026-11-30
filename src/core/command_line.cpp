#include "core/command_line.h"

#include <limits>
#include <optional>

namespace seventaskbar {
namespace {

// Entier décimal strictement positif, sans signe ni espace.
std::optional<std::uint64_t> ParseHandleValue(std::wstring_view text) noexcept {
    if (text.empty()) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    for (const wchar_t c : text) {
        if (c < L'0' || c > L'9') {
            return std::nullopt;
        }
        const auto digit = static_cast<std::uint64_t>(c - L'0');
        if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) {
            return std::nullopt;
        }
        value = value * 10 + digit;
    }
    if (value == 0) {
        return std::nullopt;
    }
    return value;
}

}  // namespace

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
    if (args.size() == 3 && args[0] == L"--watchdog") {
        const auto parent = ParseHandleValue(args[1]);
        const auto ready = ParseHandleValue(args[2]);
        if (parent && ready) {
            return {Command::Watchdog, *parent, *ready};
        }
    }
    return {Command::Invalid};
}

}  // namespace seventaskbar
