#include "core/command_line.h"

namespace seventaskbar {

Command ParseCommandLine(std::span<const std::wstring_view> args) noexcept {
    if (args.empty()) {
        return Command::Run;
    }
    if (args.size() == 1 && args.front() == L"--restore") {
        return Command::Restore;
    }
    return Command::Invalid;
}

}  // namespace seventaskbar
