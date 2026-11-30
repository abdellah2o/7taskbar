#include <array>
#include <cstdio>
#include <optional>
#include <string_view>
#include <vector>

#include "core/animation.h"
#include "core/color.h"
#include "core/command_line.h"
#include "core/geometry.h"
#include "core/icon_color.h"
#include "core/layout.h"
#include "core/restore_state.h"
#include "core/tasks.h"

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

void EligibilityTests() {
    WindowTraits normal;
    normal.visible = true;
    Check(IsTaskbarWindow(normal), "fenetre ordinaire");

    const auto with = [&normal](bool WindowTraits::* field, bool value) {
        WindowTraits w = normal;
        w.*field = value;
        return w;
    };
    Check(!IsTaskbarWindow(with(&WindowTraits::visible, false)), "invisible");
    Check(!IsTaskbarWindow(with(&WindowTraits::cloaked, true)), "cloaked");
    Check(!IsTaskbarWindow(with(&WindowTraits::onCurrentDesktop, false)),
          "autre bureau virtuel");
    Check(!IsTaskbarWindow(with(&WindowTraits::toolWindow, true)), "fenetre outil");
    Check(!IsTaskbarWindow(with(&WindowTraits::hasOwner, true)), "avec proprietaire");
    Check(!IsTaskbarWindow(with(&WindowTraits::noActivate, true)), "non activable");

    WindowTraits owned = with(&WindowTraits::hasOwner, true);
    owned.appWindow = true;
    Check(IsTaskbarWindow(owned), "proprietaire mais WS_EX_APPWINDOW");
    owned.toolWindow = true;
    Check(!IsTaskbarWindow(owned), "fenetre outil exclue malgre WS_EX_APPWINDOW");
}

void SyncOrderTests() {
    using List = std::vector<int>;
    Check(SyncOrder(List{}, List{1, 2}) == List{1, 2}, "premiers boutons");
    Check(SyncOrder(List{1, 2, 3}, List{3, 2, 1}) == List{1, 2, 3},
          "l'ordre Z ne deplace pas les boutons");
    Check(SyncOrder(List{1, 2, 3}, List{4, 3, 1}) == List{1, 3, 4},
          "fermeture et ouverture");
    Check(SyncOrder(List{1}, List{2, 2}) == List{2}, "doublon ignore");
}

void ClickTests() {
    Check(DecideClick(false, false, true) == ClickAction::Activate, "activer");
    Check(DecideClick(true, false, true) == ClickAction::Minimize, "reduire l'active");
    Check(DecideClick(true, false, false) == ClickAction::Activate, "non reductible");
    Check(DecideClick(false, true, true) == ClickAction::Restore, "restaurer");
    Check(DecideClick(true, true, true) == ClickAction::Restore,
          "reduite mais au premier plan");
}

void LayoutTests() {
    const auto two = LayoutButtons(70, 1920, 50, 2, 63, 3);
    Check(two.size() == 2 && two[0] == Rect{70, 0, 133, 50} &&
              two[1] == Rect{136, 0, 199, 50},
          "largeur preferee");
    const auto many = LayoutButtons(0, 100, 50, 4, 63, 4);
    Check(many.size() == 4 && many[0] == Rect{0, 0, 22, 50} && many[3].right <= 100,
          "boutons retrecis");
    Check(LayoutButtons(0, 100, 50, 0, 63, 3).empty(), "aucun bouton");
    Check(LayoutButtons(100, 100, 50, 2, 63, 3).empty(), "aucune place");

    Check(HitTest(two, 70, 0) == std::optional<std::size_t>{0}, "bord gauche inclus");
    Check(!HitTest(two, 133, 10), "bord droit exclu / espace");
    Check(HitTest(two, 198, 49) == std::optional<std::size_t>{1}, "second bouton");
    Check(!HitTest(two, 80, 50), "sous la barre");
}

void AnimationTests() {
    Fade fade{0.0f, 1.0f};
    fade.Step(50.0f, 100.0f, 200.0f);
    Check(fade.value == 0.5f && fade.moving(), "fondu a mi-chemin");
    fade.Step(500.0f, 100.0f, 200.0f);
    Check(fade.value == 1.0f && !fade.moving(), "fondu borne a la cible");
    fade.target = 0.0f;
    fade.Step(50.0f, 100.0f, 200.0f);
    Check(fade.value == 0.75f, "sortie plus lente");
    fade.Step(1000.0f, 100.0f, 200.0f);
    Check(fade.value == 0.0f, "retour a zero");

    Check(AttentionLevel(0.0f) == kAttentionLow, "attention : depart au minimum");
    Check(AttentionLevel(kAttentionPeriodMs * 0.5f) > 0.99f, "attention : sommet");
    Check(AttentionLevel(kAttentionPeriodMs) < kAttentionLow + 0.01f, "attention : creux");
    Check(AttentionLevel(kAttentionDurationMs) == 1.0f &&
              AttentionLevel(kAttentionDurationMs * 10) == 1.0f,
          "attention : orange fixe ensuite");
}

void IconColorTests() {
    const auto same = [](const Rgba& a, const Rgba& b) {
        return a.r == b.r && a.g == b.g && a.b == b.b;
    };
    const auto near = [](float a, float b) { return a > b - 0.02f && a < b + 0.02f; };

    Check(same(DominantColor({}), kNeutralGlow), "icone vide");

    const std::vector<std::uint32_t> grey(64, 0xFF808080u);
    Check(same(DominantColor(grey), kNeutralGlow), "icone grise");

    const std::vector<std::uint32_t> transparentRed(64, 0x10100000u);
    Check(same(DominantColor(transparentRed), kNeutralGlow), "pixels presque transparents");

    std::vector<std::uint32_t> mostlyRed(70, 0xFFC00000u);
    mostlyRed.insert(mostlyRed.end(), 20, 0xFF0000C0u);
    mostlyRed.insert(mostlyRed.end(), 200, 0xFFFFFFFFu);
    const Rgba red = DominantColor(mostlyRed);
    Check(red.r == 1.0f && near(red.g, 0.0f) && near(red.b, 0.0f),
          "rouge dominant, porte a pleine luminosite, blanc ignore");

    // 0x80004000 prémultiplié : vert à alpha 50 %.
    const std::vector<std::uint32_t> halfGreen(64, 0x80004000u);
    const Rgba green = DominantColor(halfGreen);
    Check(green.g == 1.0f && near(green.r, 0.0f), "alpha premultiplie");

    std::vector<std::uint32_t> speck(500, 0xFF808080u);
    speck.push_back(0xFFFF0000u);
    Check(same(DominantColor(speck), kNeutralGlow), "un pixel colore ne suffit pas");
}

}  // namespace

int main() {
    CommandLineTests();
    GeometryTests();
    RestoreStateTests();
    ColorTests();
    EligibilityTests();
    SyncOrderTests();
    ClickTests();
    LayoutTests();
    AnimationTests();
    IconColorTests();
    return failures == 0 ? 0 : 1;
}
