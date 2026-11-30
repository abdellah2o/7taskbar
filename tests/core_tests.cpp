#include <array>
#include <cstdio>
#include <optional>
#include <string_view>

#include "core/color.h"
#include "core/command_line.h"
#include "core/geometry.h"
#include "core/restore_state.h"

using namespace seventaskbar;

namespace {

int failures = 0;

void Check(bool condition, const char* name) {
    if (!condition) {
        std::printf("ECHEC : %s\n", name);
        ++failures;
    }
}

void CommandLineTests() {
    Check(ParseCommandLine({}).command == Command::Run, "sans argument");

    const std::array<std::wstring_view, 1> restore{L"--restore"};
    Check(ParseCommandLine(restore).command == Command::Restore, "--restore");

    const std::array<std::wstring_view, 1> unknown{L"--inconnu"};
    Check(ParseCommandLine(unknown).command == Command::Invalid, "argument inconnu");

    const std::array<std::wstring_view, 2> extra{L"--restore", L"--inconnu"};
    Check(ParseCommandLine(extra).command == Command::Invalid, "argument en trop");

    const std::array<std::wstring_view, 3> watchdog{L"--watchdog", L"412", L"96"};
    const CommandLine parsed = ParseCommandLine(watchdog);
    Check(parsed.command == Command::Watchdog && parsed.parentHandle == 412 &&
              parsed.readyHandle == 96,
          "--watchdog");

    for (const std::wstring_view bad :
         {L"", L"0", L"-1", L"12a", L"99999999999999999999999"}) {
        const std::array<std::wstring_view, 3> args{L"--watchdog", bad, L"96"};
        Check(ParseCommandLine(args).command == Command::Invalid, "--watchdog invalide");
    }
}

void GeometryTests() {
    Check(ScaleDip(40, 96) == 40, "40 dip a 100 %");
    Check(ScaleDip(40, 120) == 50, "40 dip a 125 %");
    Check(ScaleDip(40, 144) == 60, "40 dip a 150 %");
    Check(ScaleDip(1, 120) == 1, "1 dip a 125 %");
    Check(ScaleDip(1, 144) == 2, "1 dip a 150 % (arrondi)");

    Check(FitBottomBar({0, 0, 1920, 1080}, 50) == Rect{0, 1030, 1920, 1080},
          "barre en bas de l'ecran");
    Check(FitBottomBar({-1280, 0, 0, 984}, 40) == Rect{-1280, 944, 0, 984},
          "ecran a gauche, bord bas remonte");
}

void RestoreStateTests() {
    for (std::uint32_t value = 0; value <= 3; ++value) {
        const RestoreState state{value};
        Check(ParseRestoreState(SerializeRestoreState(state)) == state,
              "aller-retour de l'etat");
    }
    for (const std::string_view bad :
         {"", "7taskbar-restore 1\nabstate=", "7taskbar-restore 1\nabstate=4\n",
          "7taskbar-restore 1\nabstate=1", "7taskbar-restore 2\nabstate=1\n",
          "7taskbar-restore 1\nabstate=1\n\n"}) {
        Check(!ParseRestoreState(bad), "etat invalide rejete");
    }
    Check(ChooseOriginalState(std::nullopt, {1}) == RestoreState{1},
          "sans etat enregistre : etat courant");
    Check(ChooseOriginalState(RestoreState{0}, {1}) == RestoreState{0},
          "etat enregistre prioritaire apres un crash");
}

void ColorTests() {
    const Rgba tint = GlassTint(0xC4FF0080u, 0.5f);
    Check(tint.r == 1.0f && tint.g == 0.0f && tint.b == 128.0f / 255.0f && tint.a == 0.5f,
          "teinte depuis ARGB");
}

}  // namespace

int main() {
    CommandLineTests();
    GeometryTests();
    RestoreStateTests();
    ColorTests();
    return failures == 0 ? 0 : 1;
}
