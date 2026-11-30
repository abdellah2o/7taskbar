#include <array>
#include <cstdio>
#include <string_view>

#include "core/command_line.h"

using seventaskbar::Command;
using seventaskbar::ParseCommandLine;

namespace {

int failures = 0;

void Check(bool condition, const char* name) {
    if (!condition) {
        std::printf("ECHEC : %s\n", name);
        ++failures;
    }
}

}  // namespace

int main() {
    Check(ParseCommandLine({}) == Command::Run, "sans argument");

    const std::array<std::wstring_view, 1> restore{L"--restore"};
    Check(ParseCommandLine(restore) == Command::Restore, "--restore");

    const std::array<std::wstring_view, 1> unknown{L"--inconnu"};
    Check(ParseCommandLine(unknown) == Command::Invalid, "argument inconnu");

    const std::array<std::wstring_view, 2> extra{L"--restore", L"--inconnu"};
    Check(ParseCommandLine(extra) == Command::Invalid, "argument en trop");

    return failures == 0 ? 0 : 1;
}
