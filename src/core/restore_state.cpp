#include "core/restore_state.h"

namespace seventaskbar {
namespace {

constexpr std::string_view kHeader = "7taskbar-restore 1\nabstate=";
// ABS_AUTOHIDE (1) | ABS_ALWAYSONTOP (2)
constexpr std::uint32_t kMaxAppBarState = 3;

}  // namespace

std::string SerializeRestoreState(const RestoreState& state) {
    std::string text(kHeader);
    text += std::to_string(state.appBarState);
    text += '\n';
    return text;
}

std::optional<RestoreState> ParseRestoreState(std::string_view text) noexcept {
    // Format fixe : en-tête, un chiffre, saut de ligne final.
    if (text.size() != kHeader.size() + 2 || !text.starts_with(kHeader) ||
        text.back() != '\n') {
        return std::nullopt;
    }
    const char digit = text[kHeader.size()];
    if (digit < '0' || static_cast<std::uint32_t>(digit - '0') > kMaxAppBarState) {
        return std::nullopt;
    }
    return RestoreState{static_cast<std::uint32_t>(digit - '0')};
}

}  // namespace seventaskbar
