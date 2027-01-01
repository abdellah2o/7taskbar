#include <array>
#include <cmath>
#include <cstring>
#include <span>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "core/aero_glass.h"
#include "core/animation.h"
#include "core/bar_shade.h"
#include "core/calendar.h"
#include "core/capture_watch.h"
#include "core/color.h"
#include "core/command_line.h"
#include "core/config.h"
#include "core/geometry.h"
#include "core/groups.h"
#include "core/host_watch.h"
#include "core/hover_intent.h"
#include "core/icon_color.h"
#include "core/jump_menu_layout.h"
#include "core/language.h"
#include "core/layout.h"
#include "core/native_reveal.h"
#include "core/notify_settings.h"
#include "core/panel_layout.h"
#include "core/overflow_layout.h"
#include "core/restore_state.h"
#include "core/resize_clamp.h"
#include "core/save_delay.h"
#include "core/start_button.h"
#include "core/startup_approved.h"
#include "core/startup_report.h"
#include "core/startup_task.h"
#include "core/right_zone.h"
#include "core/tasks.h"
#include "core/thumbnail_layout.h"
#include "core/tray_icons.h"
#include "core/appbar_protocol.h"
#include "core/tray_protocol.h"
#include "core/tray_snapshot.h"
#include "core/volume_sample.h"
#include "core/wallpaper_layout.h"
#include "core/wireless.h"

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

    const std::array<std::wstring_view, 1> settings{L"--settings"};
    Check(ParseCommandLine(settings).command == Command::Settings, "--settings");

    const std::array<std::wstring_view, 1> unknown{L"--inconnu"};
    Check(ParseCommandLine(unknown).command == Command::Invalid, "argument inconnu");

    const std::array<std::wstring_view, 2> extra{L"--restore", L"--inconnu"};
    Check(ParseCommandLine(extra).command == Command::Invalid, "argument en trop");

    const std::array<std::wstring_view, 3> internal{L"--watchdog", L"412", L"96"};
    Check(ParseCommandLine(internal).command == Command::Invalid,
          "ancien mode interne refuse");

    Check(ParseProcessId(L"412") == std::optional<std::uint32_t>{412u} &&
              ParseProcessId(L"4294967295") ==
                  std::optional<std::uint32_t>{4294967295u},
          "identifiant de processus");
    for (const std::wstring_view bad :
         {L"", L"0", L"-1", L"12a", L" 12", L"4294967296", L"99999999999999999999999"}) {
        Check(!ParseProcessId(bad), "identifiant invalide");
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
    // Couleur d'Open-Shell (COLORREF) : 16486191 = 0xFB8F2F, soit #2F8FFB.
    Check(ColorRefToArgb(16486191u) == 0xFF2F8FFBu && ColorRefToArgb(0) == 0xFF000000u,
          "COLORREF vers ARGB");

    const auto openShell = ParseConfig("{\"color\": \"openshell\"}");
    const auto own = ParseConfig("{\"color\": \"#102030\"}");
    const auto automatic = ParseConfig("{\"color\": \"auto\"}");
    Check(openShell && openShell->openShellColor && !openShell->color && own &&
              !own->openShellColor && own->color == 0x102030u && automatic &&
              !automatic->openShellColor && !automatic->color && !Config{}.openShellColor,
          "couleur openshell");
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
    const auto two = LayoutButtons(70, 1920, 50, {1.0f, 1.0f}, 63, 3);
    Check(two.size() == 2 && two[0] == Rect{70, 0, 133, 50} &&
              two[1] == Rect{136, 0, 199, 50},
          "largeur preferee");
    const auto many = LayoutButtons(0, 100, 50, {1.0f, 1.0f, 1.0f, 1.0f}, 63, 4);
    Check(many.size() == 4 && many[0] == Rect{0, 0, 22, 50} && many[3].right <= 100,
          "boutons retrecis");
    Check(LayoutButtons(0, 100, 50, {}, 63, 3).empty(), "aucun bouton");
    Check(LayoutButtons(100, 100, 50, {1.0f, 1.0f}, 63, 3).empty(), "aucune place");
    const auto opening = LayoutButtons(0, 1000, 50, {1.0f, 0.5f, 1.0f}, 60, 2);
    Check(opening[1] == Rect{62, 0, 92, 50} && opening[2] == Rect{93, 0, 153, 50},
          "bouton en cours d'apparition");
    const auto gone = LayoutButtons(0, 1000, 50, {1.0f, 0.0f, 1.0f}, 60, 2);
    Check(gone[2].left == 62, "bouton disparu : aucune place");

    Check(DropIndex(two, 0) == 0 && DropIndex(two, 130) == 0 &&
              DropIndex(two, 140) == 1 && DropIndex(two, 5000) == 1,
          "emplacement de depot");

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
    // Icônes blanches de Windows 11 : contour sombre sur fond clair.
    const std::vector<std::uint32_t> white(16, 0xFFFFFFFFu);
    const std::vector<std::uint32_t> halfWhite(16, 0x80808080u);  // blanc à demi opaque
    const std::vector<std::uint32_t> colored{0xFFE04020u, 0xFF2060C0u, 0x00000000u};
    const std::vector<std::uint32_t> faint(16, 0x40404040u);  // trop transparent
    Check(MostlyLight(white) && MostlyLight(halfWhite), "icone blanche reconnue");
    Check(!MostlyLight(colored), "icone en couleur : pas de contour");
    Check(!MostlyLight(faint) && !MostlyLight({}), "rien d'opaque : pas de contour");

    const auto same = [](const Rgba& a, const Rgba& b) {
        return a.r == b.r && a.g == b.g && a.b == b.b;
    };
    const auto near = [](float a, float b) { return a > b - 0.02f && a < b + 0.02f; };

    Check(same(DominantColor({}), kNeutralGlow), "icone vide");

    // Bord blanc à moitié transparent en alpha direct : converti.
    std::array<std::uint32_t, 2> straight{0x80FFFFFFu, 0xFF102030u};
    Check(PremultiplyIfStraight(straight) && straight[0] == 0x80808080u &&
              straight[1] == 0xFF102030u,
          "alpha direct premultiplie");
    // Déjà prémultiplié, ou transparent : intact.
    std::array<std::uint32_t, 3> premultiplied{0x80808080u, 0x40102030u, 0x00000000u};
    const auto before = premultiplied;
    Check(!PremultiplyIfStraight(premultiplied) && premultiplied == before,
          "alpha premultiplie intact");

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

    // 0x80004000 prÃ©multipliÃ© : vert Ã  alpha 50 %.
    const std::vector<std::uint32_t> halfGreen(64, 0x80004000u);
    const Rgba green = DominantColor(halfGreen);
    Check(green.g == 1.0f && near(green.r, 0.0f), "alpha premultiplie");

    std::vector<std::uint32_t> speck(500, 0xFF808080u);
    speck.push_back(0xFFFF0000u);
    Check(same(DominantColor(speck), kNeutralGlow), "un pixel colore ne suffit pas");
}

std::vector<std::wstring> Describe(const std::vector<Button>& buttons) {
    std::vector<std::wstring> result;
    for (const Button& button : buttons) {
        std::wstring text = button.pin ? L"*" + button.pin->name : button.app.path;
        text += L":";
        for (const WindowId id : button.windows) {
            text += std::to_wstring(id) + L",";
        }
        result.push_back(text);
    }
    return result;
}

AppWindow Win(WindowId id, const wchar_t* path, const wchar_t* aumid = L"") {
    return {id, {aumid, path}};
}

Pin MakePin(const wchar_t* name, const wchar_t* target, const wchar_t* aumid = L"") {
    Pin pin;
    pin.name = name;
    pin.target = target;
    pin.appUserModelId = aumid;
    return pin;
}

void GroupTests() {
    using List = std::vector<std::wstring>;
    std::uint64_t next = 1;
    std::vector<Button> buttons;

    SyncButtons(buttons, {Win(1, L"a.exe"), Win(2, L"b.exe"), Win(3, L"A.EXE")}, next);
    Check(Describe(buttons) == List{L"a.exe:1,3,", L"b.exe:2,"},
          "regroupement par chemin, sans casse");

    SyncButtons(buttons, {Win(3, L"a.exe"), Win(2, L"b.exe"), Win(4, L"c.exe")}, next);
    Check(Describe(buttons) == List{L"a.exe:3,", L"b.exe:2,", L"c.exe:4,"},
          "fermeture, ouverture, ordre conserve");
    const std::uint64_t first = buttons[0].id;
    SyncButtons(buttons, {Win(3, L"a.exe")}, next);
    Check(buttons.size() == 1 && buttons[0].id == first, "identifiant stable");

    buttons.clear();
    SyncButtons(buttons, {Win(1, L"x.exe", L"App.One"), Win(2, L"y.exe", L"app.one"),
                          Win(3, L"x.exe", L"App.Two"), Win(4, L"x.exe")},
                next);
    Check(buttons.size() == 3 && buttons[0].windows.size() == 2,
          "AppUserModelID prioritaire sur le chemin");

    buttons.clear();
    SyncButtons(buttons, {Win(1, L""), Win(2, L"")}, next);
    Check(buttons.size() == 2, "fenetres non identifiees separees");
    DetachWindow(buttons, 2);
    SyncButtons(buttons, {Win(1, L""), Win(2, L"z.exe")}, next);
    Check(Describe(buttons) == List{L":1,", L"z.exe:2,"}, "identite connue plus tard");

    Check(PinMatches(MakePin(L"p", L"c:\\a.exe", L"X"), {L"x", L"d:\\other.exe"}),
          "epingle : meme identifiant");
    Check(!PinMatches(MakePin(L"p", L"c:\\a.exe", L"X"), {L"Y", L"c:\\a.exe"}),
          "epingle : identifiants differents");
    Check(PinMatches(MakePin(L"p", L"c:\\a.exe", L"X"), {L"", L"C:\\A.exe"}),
          "epingle avec identifiant, fenetre sans");
    Check(PinMatches(MakePin(L"p", L"c:\\a.exe"), {L"Chrome", L"c:\\a.exe"}),
          "epingle sans identifiant, fenetre avec");
    Check(!PinMatches(MakePin(L"p", L"", L"X"), {L"", L""}), "rien a comparer");
}

void PinTests() {
    using List = std::vector<std::wstring>;
    std::uint64_t next = 1;
    std::vector<Button> buttons;
    const Pin a = MakePin(L"A", L"a.exe");
    const Pin b = MakePin(L"B", L"b.exe");

    ApplyPins(buttons, {a, b}, next);
    Check(Describe(buttons) == List{L"*A:", L"*B:"}, "epingles au demarrage");

    SyncButtons(buttons, {Win(1, L"c.exe"), Win(2, L"b.exe"), Win(3, L"b.exe")}, next);
    Check(Describe(buttons) == List{L"*A:", L"*B:2,3,", L"c.exe:1,"},
          "les fenetres rejoignent leur epingle");
    SyncButtons(buttons, {Win(1, L"c.exe")}, next);
    Check(Describe(buttons) == List{L"*A:", L"*B:", L"c.exe:1,"},
          "une epingle reste apres fermeture");

    ApplyPins(buttons, {b, a}, next);
    Check(Describe(buttons) == List{L"*B:", L"*A:", L"c.exe:1,"},
          "ordre des epingles modifie");
    ApplyPins(buttons, {a, MakePin(L"C", L"c.exe")}, next);
    Check(Describe(buttons) == List{L"*A:", L"*C:1,", L"c.exe:"} ||
              Describe(buttons) == List{L"*A:", L"*C:1,"},
          "epingle d'une appli deja ouverte, epingle retiree");
    ApplyPins(buttons, {}, next);
    Check(buttons.size() == 1 && !buttons[0].pin, "tout desepingle");

    ApplyPins(buttons, {a, b}, next);
    Check(PinsInOrder(buttons) == std::vector<Pin>{a, b}, "epingles dans l'ordre");
    MoveItem(buttons, 1, 0);
    Check(PinsInOrder(buttons) == std::vector<Pin>{b, a}, "apres deplacement");

    // Épingles d'abord.
    {
        std::vector<Button> mixed;
        ApplyPinsFirst(mixed, {a}, next);
        SyncButtons(mixed, {Win(1, L"c.exe"), Win(2, L"d.exe")}, next);
        Check(Describe(mixed) == List{L"*A:", L"c.exe:1,", L"d.exe:2,"},
              "ordre de depart");
        // Épingler d. : il devient la dernière épingle.
        mixed[2].pin = MakePin(L"D", L"d.exe");
        Check(PinnedFirst(mixed), "epinglage : ordre change");
        Check(Describe(mixed) == List{L"*A:", L"*D:2,", L"c.exe:1,"},
              "nouvelle epingle en derniere place des epingles");
        Check(!PinnedFirst(mixed), "deja range : rien ne change");
        // Désépingler D, toujours ouvert : il
        // devient le premier des autres.
        mixed[1].pin.reset();
        PinnedFirst(mixed);
        Check(Describe(mixed) == List{L"*A:", L"d.exe:2,", L"c.exe:1,"},
              "desepingle ouvert : premier des autres");
        // Une épingle ajoutée par le fichier sur une appli ouverte placée loin :
        // elle rejoint les épingles.
        std::vector<Button> late;
        SyncButtons(late, {Win(1, L"c.exe"), Win(2, L"b.exe")}, next);
        ApplyPinsFirst(late, {a, b}, next);
        Check(Describe(late) == List{L"*A:", L"*B:2,", L"c.exe:1,"},
              "fichier : epingles devant");
        Check((SameKindRange({true, true, false, false, false}, 1) ==
               std::pair<std::size_t, std::size_t>{0, 1}) &&
                  (SameKindRange({true, true, false, false, false}, 3) ==
                   std::pair<std::size_t, std::size_t>{2, 4}) &&
                  (SameKindRange({false, false}, 0) ==
                   std::pair<std::size_t, std::size_t>{0, 1}),
              "glisser : zone de la meme sorte");
    }

    std::vector<int> items{1, 2, 3, 4};
    MoveItem(items, 0, 2);
    Check(items == std::vector<int>{2, 3, 1, 4}, "deplacement vers la droite");
    MoveItem(items, 3, 0);
    Check(items == std::vector<int>{4, 2, 3, 1}, "deplacement vers la gauche");
    MoveItem(items, 0, 9);
    Check(items == std::vector<int>{4, 2, 3, 1}, "index hors limites ignore");

    Check(Decay(100.0f, 0.0f, 50.0f) == 100.0f && Decay(100.0f, 50.0f, 50.0f) < 37.0f &&
              Decay(-100.0f, 50.0f, 50.0f) > -37.0f && Decay(0.4f, 1.0f, 50.0f) == 0.0f,
          "glissement amorti");
}

void ConfigTests() {
    Check(ParseConfig("{}") == Config{}, "objet vide : defauts");
    Check(!ParseConfig("") && !ParseConfig("[1]") && !ParseConfig("{\"barHeight\":"),
          "JSON invalide rejete");

    const auto full = ParseConfig(
        "{ // commentaire\n \"barHeight\": 500, \"iconSize\": 24, \"startZoneWidth\": -3,"
        " \"color\": \"#4b799D\", \"pins\": [ {\"name\":\"Bloc \xC3\xA9\","
        " \"target\":\"C:\\\\a.exe\"}, {\"name\":\"vide\"}, 7 ] }");
    Check(full && full->barHeight == 80 && full->iconSize == 24 &&
              full->startZoneWidth == 0,
          "nombres bornes");
    Check(full && full->color == std::optional<std::uint32_t>{0x4B799Du}, "couleur");
    Check(full && full->pins.size() == 1 && full->pins[0].name == L"Bloc \u00e9" &&
              full->pins[0].target == L"C:\\a.exe",
          "epingles, UTF-8, entrees invalides ecartees");

    const auto wrong = ParseConfig(
        "{\"barHeight\":\"haut\",\"color\":\"auto\",\"pins\":{}}");
    Check(wrong == Config{}, "mauvais types ignores");
    Check(!ParseConfig("{\"color\":\"#12345G\"}")->color, "couleur invalide");

    const Pin pin = MakePin(L"\u00c9diteur", L"C:\\e.exe", L"Ed.It");
    const auto written = ReplacePins("{\"perso\": 1, \"iconSize\": 20}", {pin});
    Check(written && written->find("\"perso\": 1") != std::string::npos,
          "cles inconnues conservees");
    const auto reread = written ? ParseConfig(*written) : std::nullopt;
    Check(reread && reread->iconSize == 20 && reread->pins == std::vector<Pin>{pin},
          "aller-retour des epingles");
    Check(!ReplacePins("{ casse", {pin}), "fichier invalide jamais ecrase");
    Check(ParseConfig(*ReplacePins("", {})) == Config{}, "creation depuis rien");
    Check(ParseConfig(DefaultConfigText()) == Config{}, "texte par defaut valide");
}

void OverflowTests() {
    Check(OverflowColumns(0) == 0 && OverflowColumns(1) == 1 && OverflowColumns(2) == 2 &&
              OverflowColumns(4) == 4 && OverflowColumns(5) == 5 && OverflowColumns(7) == 5 &&
              OverflowColumns(30) == 5,
          "panneau : jusqu'a 5 icones par ligne");
    // Sans icône : seulement la bande du bas, deux cases de large.
    const OverflowLayout empty = LayoutOverflow(0, 96);
    Check(empty.width == 108 && empty.height == 52 && empty.cells.empty(),
          "panneau vide : taille");
    Check(empty.strip == Rect{8, 8, 100, 44} && empty.nativeCell == Rect{34, 12, 74, 40},
          "panneau vide : bande et icone");
    // Deux icônes côte à côte, la bande en dessous.
    const OverflowLayout two = LayoutOverflow(2, 96);
    Check(two.width == 108 && two.height == 104, "panneau : taille");
    Check(two.cells.size() == 2 && two.cells[0] == Rect{14, 14, 54, 54} &&
              two.cells[1] == Rect{54, 14, 94, 54},
          "panneau : grille");
    Check(two.strip == Rect{8, 60, 100, 96} && two.panel == Rect{8, 8, 100, 96},
          "panneau : bande du bas");
    // Une seule icône : centrée sur deux cases de large.
    Check(LayoutOverflow(1, 96).cells[0] == Rect{34, 14, 74, 54}, "panneau : icone centree");
    const OverflowLayout seven = LayoutOverflow(7, 96);
    Check(seven.cells[4] == Rect{174, 14, 214, 54} && seven.cells[6] == Rect{54, 54, 94, 94} &&
              seven.width == 2 * 8 + 2 * 6 + 5 * 40,
          "panneau : cinq par ligne puis une seconde ligne");
    Check(LayoutOverflow(2, 120).width == 2 * 10 + 2 * 8 + 2 * 50, "panneau : 125 %");
    Check(OverflowHitTest(two, 20, 20) == 0 && OverflowHitTest(two, 60, 20) == 1,
          "panneau : icone sous le point");
    Check(OverflowHitTest(two, 60, 70) == kOverflowNativeHit, "panneau : icone de la bande");
    Check(OverflowHitTest(two, 4, 4) == -1 && OverflowHitTest(two, 12, 70) == -1,
          "panneau : ailleurs");
}

void JumpMenuTests() {
    // 96 DPI : cadre 8 + marge 3 de chaque côté, entrées de 26.
    const JumpMenuLayout small = LayoutJumpMenu({40, 60, 50, 70}, 96);
    Check(small.width == 220, "menu : largeur minimale");
    Check(small.height == 2 * 11 + 4 * 26, "menu : hauteur");
    Check(small.items.size() == 4 && small.glyphs.size() == 4 && small.texts.size() == 4,
          "menu : une ligne par entree");
    Check(small.items[0] == Rect{11, 11, 209, 37}, "menu : premiere entree");
    Check(small.items[3].bottom == small.height - 11, "menu : derniere entree en bas");
    Check(small.glyphs[1] == Rect{17, 42, 33, 58}, "menu : pictogramme centre");
    Check(small.texts[1].left == 42 && small.texts[1].right == 203, "menu : zone du texte");
    Check(small.panel == Rect{8, 8, 212, small.height - 8}, "menu : panneau");
    // Texte long : la largeur suit, puis plafonne.
    Check(LayoutJumpMenu({200}, 96).width == 6 + 16 + 9 + 200 + 18 + 22, "menu : suit le texte");
    Check(LayoutJumpMenu({900}, 96).width == 340, "menu : largeur maximale");
    // 125 % : tout est mis à l'échelle.
    const JumpMenuLayout scaled = LayoutJumpMenu({40}, 120);
    Check(scaled.width == 275 && scaled.height == 2 * 14 + 33, "menu : 125 %");
    // Entrée sous le point.
    Check(JumpMenuItemAt(small, 100, 20) == 0, "menu : point sur la premiere");
    Check(JumpMenuItemAt(small, 100, 37) == 1, "menu : bord entre deux entrees");
    Check(JumpMenuItemAt(small, 5, 20) == -1, "menu : point sur le cadre");
    Check(JumpMenuItemAt(small, 100, small.height - 2) == -1, "menu : sous les entrees");
    // Placement : centré sur le bouton, au-dessus de la barre.
    const Rect monitor{0, 0, 1920, 1080};
    const JumpMenuOrigin middle = PlaceJumpMenu({500, 1040, 556, 1080}, 1040, monitor, 220, 126, 96);
    Check(middle.x == 528 - 110 && middle.y == 1040 - 4 - 126, "menu : centre sur le bouton");
    const JumpMenuOrigin left = PlaceJumpMenu({56, 1040, 112, 1080}, 1040, monitor, 220, 126, 96);
    Check(left.x == 0, "menu : bord gauche de l'ecran");
    const JumpMenuOrigin right = PlaceJumpMenu({1880, 1040, 1920, 1080}, 1040, monitor, 220, 126, 96);
    Check(right.x == 1700, "menu : bord droit de l'ecran");
    const Rect second{1920, 0, 3840, 1080};
    Check(PlaceJumpMenu({1950, 1040, 2006, 1080}, 1040, second, 220, 126, 96).x == 1920,
          "menu : second ecran");
    Check(PlaceJumpMenu({500, 40, 556, 80}, 40, monitor, 220, 126, 96).y == 0,
          "menu : jamais au-dessus de l'ecran");
    // Clavier.
    Check(StepJumpMenu(-1, 1, 4) == 0 && StepJumpMenu(-1, -1, 4) == 3, "menu : clavier depart");
    Check(StepJumpMenu(3, 1, 4) == 0 && StepJumpMenu(0, -1, 4) == 3, "menu : clavier boucle");
    Check(StepJumpMenu(1, 1, 4) == 2 && StepJumpMenu(-1, 1, 0) == -1, "menu : clavier pas a pas");
}

void HostWatchTests() {
    using A = HostWatch::Action;
    HostWatch watch(2000, 5000);
    // Actif, barre présente : rien.
    Check(watch.Observe(true, true, true, 0) == A::None, "hote : barre presente");
    // Un raté passager ne coupe pas.
    Check(watch.Observe(true, true, false, 100) == A::None, "hote : rate passager");
    Check(watch.Observe(true, true, true, 600) == A::None, "hote : barre revenue");
    Check(watch.Observe(true, true, false, 2500) == A::None, "hote : nouveau rate, compteur repart");
    Check(watch.missingSince() == 2500, "hote : debut de l'absence");
    // Absente 2 s d'affilée : arrêt.
    Check(watch.Observe(true, true, false, 4000) == A::None, "hote : absente 1,5 s");
    Check(watch.Observe(true, true, false, 4500) == A::Stop, "hote : absente 2 s, arret");
    // Arrêté, barre toujours absente : on attend.
    Check(watch.Observe(true, false, false, 5000) == A::None, "hote : arrete, barre absente");
    // Barre revenue : relance tout de suite, puis pas plus d'une tentative / 5 s.
    Check(watch.Observe(true, false, true, 5500) == A::Start, "hote : relance");
    Check(watch.Observe(true, false, true, 6000) == A::None, "hote : pas de nouvelle tentative");
    Check(watch.Observe(true, false, true, 10500) == A::Start, "hote : nouvelle tentative");
    // Relance réussie, puis nouvel arrêt : la relance suivante est immédiate.
    Check(watch.Observe(true, true, true, 11000) == A::None, "hote : relance reussie");
    Check(watch.Observe(true, true, false, 11500) == A::None, "hote : absente a nouveau");
    Check(watch.Observe(true, true, false, 13500) == A::Stop, "hote : second arret");
    Check(watch.Observe(true, false, true, 13600) == A::Start, "hote : seconde relance immediate");
    // Non demandé : jamais de relance.
    HostWatch off(2000, 5000);
    Check(off.Observe(false, false, true, 0) == A::None, "hote : option desactivee");
}

void HoverIntentTests() {
    HoverIntent intent(400, 100, 300);
    intent.Point(1, false, 0);
    Check(!intent.Tick(399) && intent.shown() == 0, "pas avant le delai d'ouverture");
    intent.Point(1, false, 200);  // le curseur bouge sur le meme element
    Check(intent.Tick(400) && intent.shown() == 1, "ouverture apres 400 ms");
    Check(!intent.deadline(), "plus d'attente une fois ouvert");

    intent.Point(2, false, 1000);
    Check(!intent.Tick(1099) && intent.Tick(1100) && intent.shown() == 2,
          "changement rapide quand deja ouvert");

    intent.Point(0, false, 2000);
    intent.Point(0, true, 2200);  // le curseur a rejoint le panneau
    Check(!intent.Tick(5000) && intent.shown() == 2, "le panneau survole reste ouvert");
    intent.Point(0, false, 6000);
    Check(!intent.Tick(6299) && intent.Tick(6300) && intent.shown() == 0,
          "fermeture differee");

    intent.Point(3, false, 7000);
    intent.Point(0, false, 7100);
    Check(!intent.Tick(8000) && intent.shown() == 0, "passage trop bref : rien");

    intent.ShowNow(4);
    Check(intent.shown() == 4 && !intent.deadline(), "ouverture au clic");

    intent.Dismiss(4);
    intent.Point(4, false, 9000);
    Check(!intent.Tick(20000) && intent.shown() == 0, "ferme : ne rouvre pas sur place");
    intent.Point(0, false, 21000);
    intent.Point(4, false, 21100);
    Check(intent.Tick(21500) && intent.shown() == 4, "rouvre apres avoir quitte");
}

void ThumbnailLayoutTests() {
    Check(FitInside({1920, 1080}, {200, 120}) == Size{200, 112}, "paysage");
    Check(FitInside({500, 1000}, {200, 120}) == Size{60, 120}, "portrait");
    Check(FitInside({100, 50}, {200, 120}) == Size{100, 50}, "jamais agrandie");
    Check(FitInside({0, 0}, {200, 120}) == Size{200, 120}, "taille inconnue");

    const ThumbnailMetrics m;
    const Rect screen{0, 0, 1920, 1080};
    const auto two = LayoutThumbnails({{1920, 1080}, {800, 600}}, m, 960, 1030, screen);
    Check(two && two->cells.size() == 2 && two->panel.bottom == 1030, "posee sur la barre");
    Check(two && (two->panel.left + two->panel.right) / 2 == 960, "centree sur le bouton");
    Check(two && two->cells[0].image.right - two->cells[0].image.left == 200,
          "200 de large au maximum");
    Check(two && two->cells[0].cell.right == two->cells[1].cell.left, "cases contigues");
    Check(two && two->cells[0].close.right == two->cells[0].title.right &&
              two->cells[0].close.bottom <= two->cells[0].image.top,
          "bouton de fermeture hors de l'image");

    const auto left = LayoutThumbnails({{800, 600}}, m, 10, 1030, screen);
    Check(left && left->panel.left == 0, "reste dans l'ecran a gauche");
    const auto right = LayoutThumbnails({{800, 600}}, m, 1915, 1030, screen);
    Check(right && right->panel.right == 1920, "reste dans l'ecran a droite");

    const auto many = LayoutThumbnails(std::vector<Size>(12, {1920, 1080}), m, 960, 1030,
                                       screen);
    Check(many && many->panel.right - many->panel.left <= 1920 &&
              many->cells[0].image.right - many->cells[0].image.left < 200,
          "miniatures retrecies");
    Check(!LayoutThumbnails(std::vector<Size>(40, {1920, 1080}), m, 960, 1030, screen),
          "trop de fenetres : liste");
    Check(!LayoutThumbnails({}, m, 960, 1030, screen), "aucune fenetre");
}

void FlagTests() {
    const auto off = ParseConfig("{\"thumbnails\": false, \"aeroPeek\": false}");
    Check(off && !off->thumbnails && !off->aeroPeek, "drapeaux des miniatures");
    Check(ParseConfig("{\"aeroPeek\": 0}")->aeroPeek, "drapeau d'un mauvais type ignore");
}

// Construit un message tel que shell32 l'envoie.
std::vector<std::byte> TrayBytes(std::uint32_t operation, std::uint32_t window,
                                 std::uint32_t id, std::uint32_t flags,
                                 const wchar_t* tip = L"", std::uint32_t state = 0,
                                 std::uint32_t stateMask = 0, std::uint32_t version = 0,
                                 std::uint8_t guidByte = 0) {
    std::vector<std::byte> bytes(1484, std::byte{0});
    const auto write32 = [&bytes](std::size_t offset, std::uint32_t value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    };
    write32(0, kTraySignature);
    write32(4, operation);
    write32(8, 956);        // cbSize
    write32(8 + 4, window);
    write32(8 + 8, id);
    write32(8 + 12, flags);
    write32(8 + 16, 0x8123);  // message de retour
    write32(8 + 20, 0xABCD);  // icÃ´ne
    for (std::size_t i = 0; tip[i] != L'\0' && i < 128; ++i) {
        std::memcpy(bytes.data() + 8 + 24 + i * 2, &tip[i], 2);
    }
    write32(8 + 280, state);
    write32(8 + 284, stateMask);
    write32(8 + 800, version);
    bytes[8 + 936] = std::byte{guidByte};
    return bytes;
}

void AppBarProtocolTests() {
    std::vector<std::byte> bytes(64, std::byte{0});
    const auto write32 = [&bytes](std::size_t offset, std::uint32_t value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    };
    write32(0, 40);
    write32(40, 7);
    write32(56, 0x60B4);
    const auto request = ParseAppBarRequest(bytes);
    Check(request && request->message == 7 && request->process == 0x60B4,
          "message d'AppBar");
    Check(!ParseAppBarRequest(std::span(bytes).first(60)), "message d'AppBar tronque");
    write32(0, 48);
    Check(!ParseAppBarRequest(bytes), "message d'AppBar d'un autre format");

    Check(HideNativeAutoHide(4, 1, false) == 0 && HideNativeAutoHide(4, 3, false) == 2,
          "masquage automatique tu, autres drapeaux gardes");
    Check(HideNativeAutoHide(7, 0x103D6, true) == 0 &&
              HideNativeAutoHide(0xB, 0x103D6, true) == 0,
          "barre native masquee non annoncee");
    Check(HideNativeAutoHide(7, 0x103D6, false) == 0x103D6,
          "barre masquee d'un autre programme annoncee");
    Check(HideNativeAutoHide(3, 1, true) == 1 && HideNativeAutoHide(0, 1, true) == 1,
          "autres messages d'AppBar inchanges");

    Check(KeepsAutoHideGap(1038, 1040), "fenetre agrandie avec 2 px vides");
    Check(!KeepsAutoHideGap(1040, 1040) && !KeepsAutoHideGap(1039, 1040) &&
              !KeepsAutoHideGap(1030, 1040) && !KeepsAutoHideGap(1042, 1040),
          "autres hauteurs laissees telles quelles");
}

void TrayProtocolTests() {
    const auto bytes = TrayBytes(0, 0x1234, 7, 0x07, L"Infobulle");
    const auto message = ParseTrayMessage(bytes);
    Check(message && message->operation == TrayOperation::Add &&
              message->window == 0x1234 && message->id == 7 && message->flags == 7 &&
              message->callback == 0x8123 && message->icon == 0xABCD &&
              message->tip == L"Infobulle",
          "message de zone de notification");

    auto wrong = bytes;
    wrong[0] = std::byte{0};
    Check(!ParseTrayMessage(wrong), "mauvaise signature");
    Check(!ParseTrayMessage(std::span(bytes).first(963)), "message tronque");
    Check(ParseTrayMessage(std::span(bytes).first(964)).has_value(), "taille minimale");
    Check(!ParseTrayMessage(TrayBytes(9, 1, 1, 0)), "operation inconnue");
    const std::wstring full(128, L'x');
    Check(ParseTrayMessage(TrayBytes(0, 1, 1, 4, full.c_str()))->tip.size() == 128,
          "infobulle sans zero final bornee");

    TrayIconList list;
    const auto apply = [&list](const std::vector<std::byte>& data) {
        return list.Apply(*ParseTrayMessage(data));
    };
    Check(!apply(TrayBytes(1, 1, 1, 4, L"x")).changed && list.entries().empty(),
          "modification d'une icone inconnue ignoree");
    Check(apply(TrayBytes(0, 1, 1, 0x05, L"A")).changed && list.entries().size() == 1,
          "ajout");
    const std::uint64_t key = list.entries()[0].key;
    apply(TrayBytes(0, 1, 1, 0x04, L"A2"));
    Check(list.entries().size() == 1 && list.entries()[0].tip == L"A2" &&
              list.entries()[0].callback == 0x8123 && list.entries()[0].key == key,
          "ajout repete : mise a jour, champs absents conserves");
    apply(TrayBytes(4, 1, 1, 0, L"", 0, 0, 4));
    Check(list.entries()[0].version == 4, "version du protocole");
    apply(TrayBytes(1, 1, 1, 0x08, L"", 1, 1));
    Check(list.entries()[0].hidden, "icone masquee");
    apply(TrayBytes(1, 1, 1, 0x08, L"", 0, 0));
    Check(list.entries()[0].hidden, "etat hors masque ignore");
    apply(TrayBytes(0, 2, 1, 0x20, L"", 0, 0, 0, 9));
    apply(TrayBytes(1, 3, 5, 0x24, L"G", 0, 0, 0, 9));
    Check(list.entries().size() == 2 && list.entries()[1].tip == L"G" &&
              list.entries()[1].window == 3,
          "identification par GUID");
    const TrayChange removed = apply(TrayBytes(2, 1, 1, 0));
    Check(removed.changed && removed.removed == key && list.entries().size() == 1,
          "retrait");
    Check(list.RemoveIf([](const TrayEntry& e) { return e.window == 3; }) &&
              list.entries().empty(),
          "fenetre disparue");
}

void TrayLimitTests() {
    TrayIconList list;
    const auto add = [&list](std::uint32_t window, std::uint32_t id) {
        return list.Apply(*ParseTrayMessage(TrayBytes(0, window, id, 1)));
    };
    for (std::uint32_t id = 0; id < 1000; ++id) {
        add(1, id);
    }
    Check(list.entries().size() == kMaxTrayIconsPerWindow, "icones d'une fenetre bornees");
    Check(!add(1, 5000).changed && add(1, 0).changed, "au-dela : refus, mise a jour permise");
    Check(add(2, 1).entry != nullptr, "place gardee pour les autres fenetres");
    for (std::uint32_t window = 3; window < 1000; ++window) {
        add(window, 1);
    }
    Check(list.entries().size() == kMaxTrayIcons, "nombre total d'icones borne");
    list.Apply(*ParseTrayMessage(TrayBytes(2, 1, 0, 0)));
    Check(add(5000, 1).changed, "place rendue par un retrait");

    Check(IsTrayCallback(0x0400) && IsTrayCallback(0x8001) && IsTrayCallback(0xC123),
          "messages d'application acceptes pour les clics");
    Check(!IsTrayCallback(0) && !IsTrayCallback(0x0010) && !IsTrayCallback(0x0111) &&
              !IsTrayCallback(0x03FF) && !IsTrayCallback(0x10000),
          "messages de Windows refuses pour les clics");
}

void TrayRestoreTests() {
    TrayIconList list;
    TrayEntry entry;
    entry.window = 1;
    entry.id = 7;
    entry.tip = L"Reprise";
    entry.callback = 0x8001;
    const std::uint64_t key = list.Restore(entry);
    Check(key != 0 && list.entries().size() == 1 && list.entries()[0].key == key,
          "icone reprise");
    Check(list.Restore(entry) == 0 && list.entries().size() == 1, "deja la : pas de doublon");
    list.Apply(*ParseTrayMessage(TrayBytes(0, 1, 7, 0x04, L"Redeposee")));
    Check(list.entries().size() == 1 && list.entries()[0].key == key &&
              list.entries()[0].tip == L"Redeposee",
          "redeposee par son application : mise a jour");
    TrayEntry byGuid;
    byGuid.window = 2;
    byGuid.hasGuid = true;
    byGuid.guid[0] = 9;
    Check(list.Restore(byGuid) != 0, "icone a GUID reprise");
    byGuid.window = 3;
    Check(list.Restore(byGuid) == 0, "meme GUID : pas de doublon");
    list.Apply(*ParseTrayMessage(TrayBytes(0, 4, 5, 0x20, L"", 0, 0, 0, 9)));
    Check(list.entries().size() == 2 && list.entries()[1].window == 4,
          "GUID redepose par une autre fenetre");
    entry.window = 5;
    for (entry.id = 0; entry.id < 1000; ++entry.id) {
        list.Restore(entry);
    }
    Check(list.entries().size() == 2 + kMaxTrayIconsPerWindow, "reprise bornee par fenetre");
    entry.id = 1;
    for (entry.window = 6; entry.window < 1000; ++entry.window) {
        list.Restore(entry);
    }
    Check(list.entries().size() == kMaxTrayIcons, "reprise bornee au total");
}

void TrayRevisionTests() {
    TrayIconList list;
    std::uint64_t last = list.revision();
    const auto changes = [&](const std::vector<std::byte>& data) {
        list.Apply(*ParseTrayMessage(data));
        return std::exchange(last, list.revision()) != list.revision();
    };
    Check(changes(TrayBytes(0, 1, 1, 0x05, L"A")), "revision : ajout");
    Check(!changes(TrayBytes(1, 1, 1, 0x05, L"B")), "revision : infobulle sans effet");
    Check(changes(TrayBytes(1, 1, 1, 0x08, L"", 1, 1)), "revision : masquee");
    Check(!changes(TrayBytes(1, 1, 1, 0x08, L"", 1, 1)), "revision : deja masquee");
    Check(changes(TrayBytes(4, 1, 1, 0, L"", 0, 0, 4)), "revision : version du protocole");
    Check(!changes(TrayBytes(2, 9, 9, 0)), "revision : retrait d'une inconnue sans effet");
    Check(changes(TrayBytes(2, 1, 1, 0)), "revision : retrait");
}

SavedTrayIcon SampleIcon(std::uint32_t window) {
    SavedTrayIcon icon;
    icon.entry.window = window;
    icon.entry.id = 0xFFFFFFFFu;
    icon.entry.hasGuid = true;
    icon.entry.guid = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    icon.entry.callback = 0x8001;
    icon.entry.version = 4;
    icon.entry.hidden = true;
    icon.entry.tip = L"Infobulle accentuée";
    icon.process = 1234;
    icon.processStarted = 0x01DC123456789ABCull;
    icon.width = 3;
    icon.height = 2;
    icon.pixels = {0, 0xFFFFFFFFu, 0x80402010u, 4, 5, 6};
    return icon;
}

void TraySnapshotTests() {
    const auto same = [](const SavedTrayIcon& a, const SavedTrayIcon& b) {
        return a.entry.window == b.entry.window && a.entry.id == b.entry.id &&
               a.entry.hasGuid == b.entry.hasGuid && a.entry.guid == b.entry.guid &&
               a.entry.callback == b.entry.callback && a.entry.version == b.entry.version &&
               a.entry.hidden == b.entry.hidden && a.entry.tip == b.entry.tip &&
               a.process == b.process && a.processStarted == b.processStarted &&
               a.width == b.width && a.height == b.height && a.pixels == b.pixels;
    };
    SavedTrayIcon bare;  // sans infobulle, image, GUID ni heure de création
    bare.entry.window = 2;
    bare.process = 4;
    const std::string data = SerializeTrayIcons({SampleIcon(1), bare});
    const auto icons = ParseTrayIcons(data);
    Check(icons && icons->size() == 2 && same((*icons)[0], SampleIcon(1)) &&
              same((*icons)[1], bare),
          "enregistrement relu a l'identique");
    const auto none = ParseTrayIcons(SerializeTrayIcons({}));
    Check(none && none->empty(), "enregistrement sans icone");

    bool refused = !ParseTrayIcons({});
    for (std::size_t length = 0; length < data.size(); ++length) {
        refused = refused && !ParseTrayIcons(std::string_view(data).substr(0, length));
    }
    Check(refused, "fichier tronque refuse, quelle que soit la coupure");
    Check(!ParseTrayIcons(data + '\0'), "octets en trop refuses");

    // Positions dans le fichier : en-tête de 12 octets, puis la première icône.
    const auto altered = [&data](std::size_t offset, std::uint32_t value) {
        std::string copy = data;
        std::memcpy(copy.data() + offset, &value, sizeof(value));
        return ParseTrayIcons(copy);
    };
    Check(!altered(0, 0) && !altered(4, 2), "signature ou version inconnue refusee");
    Check(!altered(8, 0xFFFFFFFFu) && !altered(8, kMaxTrayIcons + 1) && !altered(8, 1),
          "nombre d'icones faux refuse");
    Check(!altered(12, 0) && !altered(12 + 36, 0), "fenetre ou processus nul refuse");
    Check(!altered(12 + 8, 4), "option inconnue refusee");
    Check(!altered(12 + 48, 129) && !altered(12 + 48, 0xFFFFFFFFu), "infobulle trop longue");
    Check(!altered(12 + 52, 81) && !altered(12 + 52, 0) && !altered(12 + 56, 0x40000000u),
          "taille d'image refusee");
    const auto close = altered(12 + 28, 0x0010);  // WM_CLOSE
    Check(close && (*close)[0].entry.callback == 0, "message de Windows retire");

    SavedTrayIcon large = SampleIcon(1);
    large.width = large.height = 81;
    large.pixels.assign(81 * 81, 0);
    SavedTrayIcon wrong = SampleIcon(1);
    wrong.pixels.pop_back();
    const auto kept = ParseTrayIcons(SerializeTrayIcons({large, wrong, SampleIcon(3)}));
    Check(kept && kept->size() == 1 && (*kept)[0].entry.window == 3,
          "icone hors limites non ecrite");
    SavedTrayIcon biggest = SampleIcon(1);
    biggest.entry.tip.assign(kTrayTipChars, L'x');
    biggest.width = biggest.height = kMaxTrayIconPixels;
    biggest.pixels.assign(std::size_t{kMaxTrayIconPixels} * kMaxTrayIconPixels, 1);
    const std::string full =
        SerializeTrayIcons(std::vector<SavedTrayIcon>(kMaxTrayIcons + 5, biggest));
    Check(full.size() == kMaxTraySnapshotBytes && ParseTrayIcons(full)->size() == kMaxTrayIcons,
          "taille maximale du fichier");
}

void SaveDelayTests() {
    SaveDelay delay(2000, 30000);
    Check(!delay.Observe(1, 0) && !delay.Observe(1, 1000) && delay.Observe(1, 2000),
          "enregistre apres deux secondes de calme");
    Check(!delay.Observe(1, 3000) && !delay.Observe(1, 99000), "rien de neuf : rien a ecrire");
    Check(!delay.Observe(2, 100000) && !delay.Observe(3, 101500) &&
              !delay.Observe(3, 102500) && delay.Observe(3, 103500),
          "un nouveau changement repousse l'enregistrement");
    int writes = 0;
    for (std::int64_t second = 0; second < 120; ++second) {
        writes += delay.Observe(static_cast<std::uint64_t>(10 + second),
                                200000 + second * 1000)
                      ? 1
                      : 0;
    }
    Check(writes >= 2 && writes <= 4, "changements sans fin : une fois toutes les 30 s environ");
    delay.Reset();
    Check(!delay.Observe(1, 500000) && delay.Observe(1, 502000), "apres remise a zero");
}

void WirelessTests() {
    Check(BarsFromQuality(0) == 0 && BarsFromQuality(1) == 1 && BarsFromQuality(20) == 1 &&
              BarsFromQuality(21) == 2 && BarsFromQuality(40) == 2 && BarsFromQuality(41) == 3 &&
              BarsFromQuality(60) == 3 && BarsFromQuality(61) == 4 && BarsFromQuality(80) == 4 &&
              BarsFromQuality(81) == 5 && BarsFromQuality(100) == 5,
          "une barre par tranche de 20 %");
    Check(BarsFromQuality(-5) == 0 && BarsFromQuality(400) == 5, "qualite hors limites");
    Check(QualityFromRssi(-100) == 0 && QualityFromRssi(-75) == 50 && QualityFromRssi(-50) == 100 &&
              QualityFromRssi(-120) == 0 && QualityFromRssi(-20) == 100,
          "qualite d'apres la puissance recue");
    Check(LinkFromState(1) == WirelessLink::Connected && LinkFromState(5) == WirelessLink::Connecting &&
              LinkFromState(6) == WirelessLink::Connecting &&
              LinkFromState(7) == WirelessLink::Connecting && LinkFromState(0) == WirelessLink::None &&
              LinkFromState(3) == WirelessLink::None && LinkFromState(4) == WirelessLink::None &&
              LinkFromState(99) == WirelessLink::None,
          "etats de la carte Wi-Fi");
    bool order = ConnectingBars(-10) == 0;
    for (int step = 0; step < 13; ++step) {
        order = order && ConnectingBars(step * kConnectingStepMs) == step % 6 &&
                ConnectingBars(step * kConnectingStepMs + kConnectingStepMs - 1) == step % 6;
    }
    Check(order, "connexion : une barre de plus a chaque pas, en boucle");

    using View = WirelessTracker::View;
    constexpr View kConnecting{NetworkKind::Connecting, -1};
    constexpr View kUnknown{NetworkKind::Wireless, -1};
    constexpr View kNone{};
    WirelessTracker t(30000, 5000);
    // Connexion complète : carte, puis réseau configuré, puis force.
    Check(t.Observe(NetworkKind::None, WirelessLink::None, {}, 0) == kNone, "aucun reseau");
    Check(t.Observe(NetworkKind::None, WirelessLink::Connecting, {}, 1000) == kConnecting,
          "association en cours");
    Check(t.Observe(NetworkKind::None, WirelessLink::Connected, {}, 2000) == kConnecting,
          "connectee, reseau pas encore configure");
    Check(t.Observe(NetworkKind::Wireless, WirelessLink::Connected, {}, 3000) == kConnecting,
          "force pas encore connue : toujours en attente");
    Check(t.Observe(NetworkKind::Wireless, WirelessLink::Connected, 90, 4000) ==
              View{NetworkKind::Wireless, 5},
          "force lue");
    // Force illisible : la dernière connue d'abord, puis inconnue.
    Check(t.Observe(NetworkKind::Wireless, WirelessLink::Connected, 50, 5000) ==
              View{NetworkKind::Wireless, 3},
          "force plus faible");
    Check(t.Observe(NetworkKind::Wireless, WirelessLink::Connected, {}, 6000) ==
                  View{NetworkKind::Wireless, 3} &&
              t.Observe(NetworkKind::Wireless, WirelessLink::Connected, {}, 10999) ==
                  View{NetworkKind::Wireless, 3},
          "un rate passager garde la derniere force");
    Check(t.Observe(NetworkKind::Wireless, WirelessLink::Connected, {}, 11000) == kUnknown &&
              t.Observe(NetworkKind::Wireless, WirelessLink::Connected, {}, 90000) == kUnknown,
          "au bout de 5 s : force inconnue, et elle le reste");
    Check(t.Observe(NetworkKind::Wireless, WirelessLink::Connected, 15, 91000) ==
              View{NetworkKind::Wireless, 1},
          "de nouveau lisible");
    // Changement de réseau : l'ancienne force est oubliée.
    Check(t.Observe(NetworkKind::Wireless, WirelessLink::Connecting, 90, 92000) == kConnecting &&
              t.Observe(NetworkKind::Wireless, WirelessLink::Connected, {}, 93000) == kConnecting,
          "reconnexion : l'ancienne force ne revient pas");
    // Service Wi-Fi muet alors que le réseau marche.
    WirelessTracker mute(30000, 5000);
    Check(mute.Observe(NetworkKind::Wireless, WirelessLink::None, {}, 0) == kConnecting &&
              mute.Observe(NetworkKind::Wireless, WirelessLink::None, {}, 5000) == kUnknown,
          "service muet : force inconnue");
    // Connectée à un point d'accès qui ne donne jamais de réseau.
    WirelessTracker stuck(30000, 5000);
    Check(stuck.Observe(NetworkKind::None, WirelessLink::Connected, {}, 0) == kConnecting &&
              stuck.Observe(NetworkKind::None, WirelessLink::Connected, {}, 29999) == kConnecting &&
              stuck.Observe(NetworkKind::None, WirelessLink::Connected, {}, 30000) == kNone &&
              stuck.Observe(NetworkKind::None, WirelessLink::Connected, {}, 60000) == kNone,
          "sans reseau configure : l'animation s'arrete a 30 s");
    Check(stuck.Observe(NetworkKind::None, WirelessLink::Connecting, {}, 61000) == kConnecting &&
              stuck.Observe(NetworkKind::None, WirelessLink::Connected, {}, 62000) == kConnecting,
          "nouvel essai : nouveau delai");
    Check(stuck.Observe(NetworkKind::Wired, WirelessLink::Connecting, 90, 63000) ==
              View{NetworkKind::Wired, -1},
          "le cable passe avant le Wi-Fi");
    Check(stuck.Observe(NetworkKind::None, WirelessLink::None, {}, 64000) == kNone, "deconnecte");
}

void CalendarDateTests() {
    Check(WeekdayOf({2026, 12, 31}) == 3 && WeekdayOf({2000, 1, 1}) == 5 &&
              WeekdayOf({1900, 1, 1}) == 0 && WeekdayOf({2099, 12, 31}) == 3,
          "jours de la semaine");
    Check(DaysInMonth(2024, 2) == 29 && DaysInMonth(2100, 2) == 28 && DaysInMonth(2000, 2) == 29 &&
              DaysInMonth(2026, 2) == 28 && DaysInMonth(2026, 4) == 30 &&
              DaysInMonth(2026, 12) == 31,
          "longueur des mois");
    // Toute la plage du calendrier, jour par jour.
    bool continuous = true;
    CalendarDate date = kFirstCalendarDate;
    const int first = DayNumber(date);
    const int last = DayNumber(kLastCalendarDate);
    for (int n = first; n <= last; ++n) {
        continuous = continuous && DateFromDayNumber(n) == date && DayNumber(date) == n &&
                     WeekdayOf(date) == (n - first) % 7;
        if (++date.day > DaysInMonth(date.year, date.month)) {
            date.day = 1;
            if (++date.month > 12) {
                date.month = 1;
                ++date.year;
            }
        }
    }
    Check(continuous && last - first + 1 == 73049, "deux siecles sans trou");
}

void CalendarModelTests() {
    // Relevé sur Windows 7, au 31 décembre 2026.
    CalendarModel m({2026, 12, 31}, 0);
    auto cells = m.Cells();
    Check(cells.size() == 42 && cells[0].date == CalendarDate{2026, 11, 30} && cells[0].outside &&
              cells[1].date == CalendarDate{2026, 12, 1} && !cells[1].outside &&
              cells[41].date == CalendarDate{2027, 1, 10} && m.SelectedCell() == 31,
          "decembre 2026");
    Check(m.Turn(1) && m.selected() == CalendarDate{2027, 1, 1}, "fleche : le premier du mois");
    m.GoTo({2026, 6, 1});
    cells = m.Cells();
    Check(cells[0].date == CalendarDate{2026, 5, 25} && cells[7].date == CalendarDate{2026, 6, 1} &&
              m.SelectedCell() == 7,
          "un mois qui commence un lundi garde une semaine au-dessus");
    CalendarModel sunday({2026, 6, 1}, 6);
    Check(sunday.Cells()[0].date == CalendarDate{2026, 5, 31} && sunday.SelectedCell() == 1,
          "semaine commencant le dimanche");
    m.GoTo({2026, 6, 8});
    Check(m.TurnKeepingDay(-1) && m.selected() == CalendarDate{2026, 5, 8}, "page : le meme jour");
    m.GoTo({2026, 1, 31});
    Check(m.TurnKeepingDay(1) && m.selected() == CalendarDate{2026, 2, 28}, "jour ramene au mois");
    m.GoTo({2026, 12, 31});
    Check(m.Move(1, 0) && m.selected() == CalendarDate{2027, 1, 1} && m.Move(0, -1) &&
              m.selected() == CalendarDate{2026, 12, 25},
          "fleches du clavier");

    // Année, décennie, siècle.
    m.GoTo({2026, 12, 31});
    Check(m.ZoomOut() && m.view() == CalendarView::Year && m.Cells().size() == 12 &&
              m.SelectedCell() == 11,
          "vue de l'annee");
    Check(m.Turn(1) && m.selected() == CalendarDate{2027, 1, 31} && m.Choose(5) &&
              m.view() == CalendarView::Month && m.selected() == CalendarDate{2027, 6, 30},
          "annee suivante puis juin : le 30");
    m.GoTo({2026, 12, 31});
    m.ZoomOut();
    m.ZoomOut();
    cells = m.Cells();
    Check(m.view() == CalendarView::Decade && cells[0].date.year == 2019 && cells[0].outside &&
              cells[1].date.year == 2020 && cells[11].date.year == 2030 && cells[11].outside &&
              m.SelectedCell() == 7 && m.Origin() == 2020,
          "vue de la decennie");
    Check(m.ZoomOut() && !m.ZoomOut(), "le siecle est la plus grande vue");
    cells = m.Cells();
    Check(cells[0].date.year == 1990 && cells[0].outside && cells[10].date.year == 2090 &&
              !cells[11].valid && m.SelectedCell() == 3 && !m.Neighbor(1) && m.Neighbor(-1),
          "2000-2099 : rien apres");
    Check(!m.Choose(11) && !m.Choose(-1) && !m.Choose(12), "case vide ou absente : rien");
    Check(m.Turn(-1) && m.Origin() == 1900 && !m.Cells()[0].valid && !m.Neighbor(-1) &&
              m.SelectedCell() == 1,
          "1900-1999 : rien avant");
    Check(m.Choose(1) && m.view() == CalendarView::Decade && m.Choose(1) && m.Choose(0) &&
              m.view() == CalendarView::Month && m.selected() == CalendarDate{1900, 1, 31},
          "retour jusqu'au jour");
    Check(!m.Turn(-1), "pas de mois avant janvier 1900");
    m.GoTo({1900, 1, 1});
    Check(!m.Cells()[0].valid && m.Cells()[7].valid && !m.Move(-1, 0) && !m.Move(0, -1),
          "limite basse");
    m.GoTo(kLastCalendarDate);
    Check(!m.Turn(1) && !m.Move(1, 0) && !m.TurnKeepingDay(1) && !m.Cells()[41].valid,
          "limite haute");
}

// Barre de Windows 7 relevée devant sept fonds unis, couleur d'origine (#74B8FC).
void AeroGlassTests() {
    struct Sample {
        std::uint32_t behind;
        std::uint32_t seen;
    };
    constexpr Sample kSamples[] = {
        {0x000000, 0x090F14}, {0x808080, 0x617589}, {0xFFFFFF, 0xB8DBFD}, {0xFF0000, 0x91202B},
        {0x00FF00, 0x2DC462}, {0x0000FF, 0x0D1499}, {0x1E8CF0, 0x307ABE},
    };
    const auto near = [](const Rgba& a, const Rgba& b, float gap) {
        return std::abs(a.r - b.r) * 255.0f <= gap && std::abs(a.g - b.g) * 255.0f <= gap &&
               std::abs(a.b - b.b) * 255.0f <= gap;
    };
    bool exact = true;
    for (const Sample& sample : kSamples) {
        exact = exact && near(ThroughGlass(GlassTint(sample.behind, 1.0f), 0xFF74B8FCu,
                                           AeroGlassFor(1.0f)),
                              GlassTint(sample.seen, 1.0f), 1.5f);
    }
    Check(exact, "verre : les sept couleurs relevees sous Windows 7");
    const Rgba blue = GlassTint(0x1E8CF0, 1.0f);
    Check(near(ThroughGlass(blue, 0xFF74B8FCu, AeroGlassFor(0.0f)), blue, 0.1f),
          "verre a 0 : le fond seul");
    // Sans pouvoir lire le fond : juste pour un gris moyen.
    const Rgba gray{0.5f, 0.5f, 0.5f, 1.0f};
    const Rgba layer = GlassWithoutBehind(0xFF74B8FCu, 1.0f);
    const auto over = [&](float back, float front) {
        return front * layer.a + back * (1.0f - layer.a);
    };
    Check(near({over(gray.r, layer.r), over(gray.g, layer.g), over(gray.b, layer.b), 1.0f},
               ThroughGlass(gray, 0xFF74B8FCu, AeroGlassFor(1.0f)), 0.5f) &&
              GlassWithoutBehind(0xFF74B8FCu, 0.0f).a == 0.0f,
          "verre sans fond : couche unie equivalente");
}

// Part du verre gardée, relevée sous Windows 7 à gauche de la barre (bouton Démarrer de 54).
void BarShadeTests() {
    struct Sample {
        int x;
        float kept;
    };
    constexpr Sample kSamples[] = {{0, 0.771f},  {52, 0.772f}, {55, 0.772f}, {58, 0.784f},
                                   {62, 0.804f}, {66, 0.826f}, {70, 0.851f}, {74, 0.878f},
                                   {78, 0.906f}, {82, 0.933f}, {86, 0.959f}, {90, 0.979f},
                                   {94, 0.996f}, {97, 1.0f},   {400, 1.0f}};
    const BarEnds ends = BarEndsFor(59, 1060, 1265, 96);
    Check(ends.left == 54 && ends.right == 1055 && ends.stop == 1265, "bouts de la barre : pleins jusqu'a 54 et 1055");
    bool same = true;
    for (const Sample& sample : kSamples) {
        const float middle = static_cast<float>(sample.x - ends.left) + 0.5f;
        same = same && std::abs(1.0f - BarShadeAt(middle) - sample.kept) < 0.006f;
    }
    Check(same, "bouts de la barre : meme fondu que Windows 7");
    const BarEnds twice = BarEndsFor(118, 2120, 2530, 192);
    Check(twice.left == 108 && twice.right == 2110 && BarEndsFor(0, 1060, 1265, 96).left == 0,
          "bouts de la barre : a 200 %, et sans bouton Demarrer");
}

void PanelLayoutTests() {
    // Positions relevées sur Windows 7 : écran de 1280 sur 954, barre à 914.
    const Rect screen{0, 0, 1280, 954};
    Check(PlacePanel({1158, 914, 1182, 954}, 914, screen, kVolumePanelDip, 96) ==
              Rect{1128, 601, 1212, 906},
          "volume centre sur son icone");
    Check(PlacePanel({1182, 914, 1265, 954}, 914, screen, kCalendarPanelDip, 96) ==
              Rect{927, 643, 1272, 906},
          "calendrier contre le bord droit");
    Check(PlacePanel({0, 914, 24, 954}, 914, screen, kVolumePanelDip, 96).left == 8,
          "pas hors de l'ecran a gauche");
    bool same = true;
    for (int volume = 0; volume <= 100; ++volume) {
        same = same && VolumeAt(VolumeY(volume)) == volume;
    }
    Check(same && VolumeAt(0) == 100 && VolumeAt(999) == 0, "curseur et volume se correspondent");
    Check(VolumeY(82) > 97.0 && VolumeY(82) < 98.5, "curseur a 82 comme sous Windows 7");
    Check(VolumePartAt(41, 38) == VolumePart::Device && VolumePartAt(38, 98) == VolumePart::Slider &&
              VolumePartAt(42, 221) == VolumePart::Mute && VolumePartAt(42, 276) == VolumePart::Mixer &&
              VolumePartAt(3, 100) == VolumePart::None && VolumePartAt(42, 245) == VolumePart::None,
          "zones du volume");
    // Clic maintenu, relevé sous Windows 7. Une page à l'appui, puis toutes les 500 ms et
    // à chaque mouvement de la souris ; ici, `aims` : hauteur de la souris à chaque page.
    const auto hold = [](int volume, std::initializer_list<int> aims) {
        const int way = VolumePageWay(VolumeY(*aims.begin()), volume);
        for (const int aim : aims) {
            volume = VolumeAfterPage(VolumeY(aim), volume, way);
        }
        return volume;
    };
    Check(hold(70, {60}) == 50 && hold(70, {60, 60, 60, 60}) == 50 &&
              hold(50, {60, 60, 60, 60}) == 70,
          "clic maintenu : une page trop loin, et il y reste");
    Check(hold(50, {95}) == 70 && hold(50, {95, 95, 95, 95}) == 90 &&
              hold(50, {88, 88, 88, 88}) == 90 && hold(0, {100, 100, 100, 100, 100}) == 100 &&
              hold(100, {0, 0, 0, 0, 0, 0}) == 0,
          "clic maintenu : page apres page jusqu'a la souris");
    Check(hold(70, {60, 20, 20, 20}) == 10 && hold(70, {60, 90, 90}) == 50 &&
              hold(70, {60, 10, 10, 95}) == 10,
          "clic maintenu : suit la souris, sans jamais changer de sens");
    Check(VolumePageWay(139, 40) == 1 && VolumePageWay(140, 40) == 0 &&
              VolumePageWay(128, 60) == 0 && VolumePageWay(129, 60) == -1,
          "clic maintenu : arret au pixel pres comme Windows 7");
    bool settles = true;
    for (int from = 0; from <= 100; ++from) {
        for (int aim = 0; aim <= 100; ++aim) {
            const int there = hold(from, {aim, aim, aim, aim, aim, aim});
            settles = settles && there == hold(from, {aim, aim, aim, aim, aim, aim, aim}) &&
                      std::abs(there - aim) <= kVolumePage;
        }
    }
    Check(settles, "clic maintenu : le curseur s'arrete toujours");
    bool letters = true;
    for (wchar_t c = L'a'; c <= L'z'; ++c) {
        const VolumeTyping wanted = c == L'm'   ? VolumeTyping::Mixer
                                    : c == L'v' ? VolumeTyping::Nothing
                                                : VolumeTyping::Sample;
        letters = letters && VolumeAfterCharacter(c) == wanted &&
                  VolumeAfterCharacter(static_cast<wchar_t>(c - L'a' + L'A')) == wanted;
    }
    Check(letters, "lettres : ding, sauf M (melangeur) et V (rien)");
    Check(VolumeAfterCharacter(L'1') == VolumeTyping::Sample &&
              VolumeAfterCharacter(L',') == VolumeTyping::Sample &&
              VolumeAfterCharacter(L'\b') == VolumeTyping::Sample &&
              VolumeAfterCharacter(0x01) == VolumeTyping::Sample &&
              VolumeAfterCharacter(L' ') == VolumeTyping::Nothing &&
              VolumeAfterCharacter(L'\t') == VolumeTyping::Nothing &&
              VolumeAfterCharacter(L'\r') == VolumeTyping::Nothing &&
              VolumeAfterCharacter(0x1B) == VolumeTyping::Nothing,
          "autres touches : ding, sauf Espace, Tab, Entree et Echap");
    Check(OnVolumeThumb(38, 98, 82) && !OnVolumeThumb(38, 120, 82) && !OnVolumeThumb(52, 98, 82),
          "souris sur le curseur");
    using View = CalendarView;
    bool cells = true;
    for (const View view : {View::Month, View::Year, View::Century}) {
        for (int i = 0; i < (view == View::Month ? 42 : 12); ++i) {
            const Rect r = CalendarCellDip(view, i);
            cells = cells &&
                    CalendarPartAt(view, r.left, r.top) == CalendarHit{CalendarPart::Cell, i} &&
                    CalendarPartAt(view, r.right - 0.1, r.bottom - 0.1) ==
                        CalendarHit{CalendarPart::Cell, i};
        }
    }
    Check(cells, "chaque case repond sur toute sa surface");
    Check(CalendarPartAt(View::Month, 28, 65).part == CalendarPart::Back &&
              CalendarPartAt(View::Month, 176, 65).part == CalendarPart::Forward &&
              CalendarPartAt(View::Month, 102, 66).part == CalendarPart::Title &&
              CalendarPartAt(View::Month, 170, 28).part == CalendarPart::Date &&
              CalendarPartAt(View::Month, 170, 234).part == CalendarPart::Settings &&
              CalendarPartAt(View::Month, 256, 114).part == CalendarPart::None &&
              CalendarPartAt(View::Month, 60, 88).part == CalendarPart::None,
          "zones du calendrier");
}

void RightZoneTests() {
    const RightZoneMetrics m;
    const auto layout = LayoutRightZone(1000, 50, m, {true, 2, 3, 70});
    Check(layout.items.size() == 8, "nombre d'elements");
    Check(layout.items.back().kind == ZoneKind::ShowDesktop &&
              layout.items.back().bounds == Rect{985, 0, 1000, 50},
          "bouton du bureau tout a droite");
    Check(layout.items[6].kind == ZoneKind::Clock &&
              layout.items[6].bounds == Rect{915, 0, 985, 50},
          "horloge collee au bouton du bureau");
    Check(layout.items[5].kind == ZoneKind::SystemIcon &&
              layout.items[5].bounds == Rect{887, 0, 911, 50},
          "4 avant l'horloge, cases de 24");
    Check(layout.items[0].bounds == Rect{767, 0, 791, 50}, "case de la fleche");
    const auto noClock = LayoutRightZone(1000, 50, m, {false, 0, 1, 0});
    Check(noClock.items.size() == 2 && noClock.items[0].bounds == Rect{957, 0, 981, 50},
          "sans horloge : 4 avant le bouton du bureau");
    Check(layout.items[0].kind == ZoneKind::Arrow &&
              layout.items[1].kind == ZoneKind::TrayIcon && layout.items[1].index == 0 &&
              layout.items[3].kind == ZoneKind::SystemIcon && layout.items[3].index == 0,
          "ordre de gauche a droite");
    for (std::size_t i = 1; i < layout.items.size(); ++i) {
        Check(layout.items[i - 1].bounds.right <= layout.items[i].bounds.left,
              "aucun recouvrement");
    }
    Check(layout.left == layout.items[0].bounds.left - m.gap, "limite pour les boutons");
    Check(LayoutRightZone(40, 50, m, {true, 9, 3, 70}).left == 0, "ecran trop etroit");

    // Bouton de langue de 20 : à gauche de la flèche, avec l'écart de 6.
    RightZoneContent withLanguage{true, 2, 3, 70};
    withLanguage.languageWidth = 20;
    const auto language = LayoutRightZone(1000, 50, m, withLanguage);
    Check(language.items.size() == 9 && language.items[0].kind == ZoneKind::Language &&
              language.items[0].bounds == Rect{741, 0, 767, 50} &&
              language.items[1].kind == ZoneKind::Arrow,
          "bouton de langue avant la fleche");
    Check(language.left == 735, "limite des boutons avec la langue");
}

void LanguageTests() {
    Check(LanguageAbbreviation(L"fr-FR") == L"FR" && LanguageAbbreviation(L"en-US") == L"EN",
          "abreviation de la langue");
    Check(LanguageAbbreviation(L"quz-PE") == L"QUZ" && LanguageAbbreviation(L"de") == L"DE",
          "trois lettres, sans region");
    Check(LanguageAbbreviation(L"").empty() && LanguageAbbreviation(L"x-abc").empty() &&
              LanguageAbbreviation(L"f1-FR").empty() && LanguageAbbreviation(L"abcd-EF").empty(),
          "nom invalide");
}

void TrayConfigTests() {
    const Config defaults;
    Check(defaults.systemIcons && !defaults.experimentalTrayHost,
          "hebergement desactive par defaut");
    // L'ancienne clé trayVisibleIcons est ignorée (c'est Windows qui décide).
    const auto set = ParseConfig(
        "{\"experimentalTrayHost\": true, \"systemIcons\": false, "
        "\"trayVisibleIcons\": 99}");
    Check(set && set->experimentalTrayHost && !set->systemIcons,
          "options de la zone de notification");

    // Réglages de Windows 11 pour les icônes.
    const auto guid = ParseGuidBytes(L"{7820AE81-23E3-4229-82C1-E41CB67D5B9C}");
    Check(guid && *guid == GuidBytes{0x81, 0xAE, 0x20, 0x78, 0xE3, 0x23, 0x29, 0x42, 0x82,
                                     0xC1, 0xE4, 0x1C, 0xB6, 0x7D, 0x5B, 0x9C},
          "guid : octets en memoire");
    Check(ParseGuidBytes(L"{7820ae81-23e3-4229-82c1-e41cb67d5b9c}") == guid,
          "guid : minuscules");
    Check(!ParseGuidBytes(L"7820AE81-23E3-4229-82C1-E41CB67D5B9C") &&
              !ParseGuidBytes(L"{7820AE81-23E3-4229-82C1-E41CB67D5B9X}") &&
              !ParseGuidBytes(L"{7820AE81+23E3-4229-82C1-E41CB67D5B9C}"),
          "guid : formats refuses");
    const std::vector<NotifySetting> settings{
        {L"C:\\Apps\\OneDrive.exe", 0x1F5u, std::nullopt, true},
        {L"C:\\Apps\\Steam.exe", 1u, std::nullopt, false},
        {L"C:\\Apps\\Discord.exe", std::nullopt, guid, true},
    };
    Check(IsPromotedIcon(settings, L"c:/apps/onedrive.EXE", 0x1F5u, nullptr),
          "icone affichee par Windows (UID, casse et barres)");
    Check(!IsPromotedIcon(settings, L"C:\\Apps\\OneDrive.exe", 2u, nullptr),
          "autre UID du meme programme : masquee");
    Check(!IsPromotedIcon(settings, L"C:\\Apps\\Steam.exe", 1u, nullptr),
          "IsPromoted a 0 : masquee");
    Check(IsPromotedIcon(settings, L"C:\\Apps\\Discord.exe", 0u, &*guid),
          "icone a GUID affichee");
    const GuidBytes other{};
    Check(!IsPromotedIcon(settings, L"C:\\Apps\\Discord.exe", 0u, &other),
          "autre GUID : masquee");
    Check(!IsPromotedIcon(settings, L"C:\\Apps\\Inconnu.exe", 0u, nullptr),
          "sans reglage : masquee");
}

void LabelAndStartupTests() {
    // Choix du Gestionnaire des tâches pour le démarrage.
    const std::uint8_t enabled[12] = {0x02};
    const std::uint8_t enabledToo[12] = {0x06};
    const std::uint8_t disabled[12] = {0x03, 0, 0, 0, 0x10, 0x20, 0x30, 0x40};
    const std::uint8_t disabledToo[12] = {0x07};
    Check(StartupApprovedAllows(nullptr, 0), "demarrage : sans valeur, actif");
    Check(StartupApprovedAllows(enabled, 12) && StartupApprovedAllows(enabledToo, 12),
          "demarrage : actif (02, 06)");
    Check(!StartupApprovedAllows(disabled, 12) && !StartupApprovedAllows(disabledToo, 12),
          "demarrage : desactive (03, 07)");
    Check(StartupApprovedAllows(disabled, 0), "demarrage : valeur vide, actif");
    Check(StartupTaskName(L"PC\\aagam") == L"7taskbar (aagam)", "tache : nom sans le domaine");
    Check(StartupTaskName(L"aagam") == L"7taskbar (aagam)", "tache : nom simple");
    Check(StartupTaskName(L"a:b|c") == L"7taskbar (a_b_c)", "tache : caracteres interdits");
    Check(StartupTaskName(L"") == L"7taskbar", "tache : compte inconnu");
    Check(ShouldMigrateRunEntry(false, true, true), "tache : entree Run active convertie");
    Check(!ShouldMigrateRunEntry(true, true, true), "tache : deja presente, pas de conversion");
    Check(!ShouldMigrateRunEntry(false, true, false),
          "tache : entree desactivee dans le Gestionnaire gardee");
    Check(!ShouldMigrateRunEntry(false, false, true), "tache : rien a convertir");
    {
        // Fenetre avec bordures invisibles de 8 (cadre visible : 8 de moins de
        // chaque cote sauf en haut), barre a 1040.
        const Rect start{100, 100, 916, 708};
        const Rect pulled{100, 100, 916, 1068};  // bord bas tire jusqu'a 1068
        const Rect frame{108, 100, 908, 1060};
        const auto clamped = ClampBottomResize(start, pulled, frame, 1040);
        Check(clamped && *clamped == Rect{100, 100, 916, 1048},
              "bord bas : ramene au haut de la barre (cadre visible)");
        Check(!ClampBottomResize(start, Rect{100, 100, 916, 1000}, Rect{108, 100, 908, 992}, 1040),
              "bord bas : au-dessus de la barre, rien");
        Check(!ClampBottomResize(start, Rect{100, 460, 916, 1068}, Rect{108, 460, 908, 1060}, 1040),
              "bord bas : simple deplacement, rien");
        Check(!ClampBottomResize(Rect{100, 400, 916, 1068}, Rect{100, 300, 916, 1068},
                                 Rect{108, 300, 908, 1060}, 1040),
              "bord bas : agrandie par le haut, rien");
        Check(!ClampBottomResize(Rect{100, 1045, 916, 1070}, Rect{100, 1045, 916, 1078},
                                 Rect{108, 1045, 908, 1070}, 1040),
              "bord bas : fenetre deja dans la barre, rien");
        Check(!ClampBottomResize(start, pulled, frame, 1060), "bord bas : pile au bord, rien");
    }
    {
        StartupReport report;
        report.explorerAgeMs = 1500;
        report.nativeAutoHide = true;
        report.workAreaBottom = 1080;
        report.screenBottom = 1080;
        report.reservedAfterMs = 120;
        report.activatedAfterMs = 900;
        Check(FormatStartupReport(report) ==
                  L"Lancement : Explorateur lancé depuis 1500 ms ; barre de Windows en "
                  L"masquage automatique, zone de travail jusqu'à 1080 sur 1080 ; place "
                  L"réservée après 120 ms, barre prête après 900 ms",
              "journal de lancement");
        report.explorerAgeMs.reset();
        report.nativeAutoHide = false;
        Check(FormatStartupReport(report).starts_with(L"Lancement : barre de Windows visible"),
              "journal de lancement sans Explorateur");
    }

    const std::vector<ButtonSize> sizes{{1.0f, 200, 50}, {1.0f, 50, 50}, {1.0f, 200, 50}};
    const auto wide = LayoutButtons(0, 1000, 50, sizes, 0);
    Check(wide[0].right == 200 && wide[1] == Rect{200, 0, 250, 50} && wide[2].right == 450,
          "libelles a leur largeur");
    const auto squeezed = LayoutButtons(0, 300, 50, sizes, 0);
    Check(squeezed[0].right == 125 && squeezed[1].right - squeezed[1].left == 50 &&
              squeezed[2].right == 300,
          "les libelles retrecissent d'abord");
    const auto tiny = LayoutButtons(0, 90, 50, sizes, 0);
    Check(tiny[0].right == 30 && tiny[2].right == 90, "puis tout retrecit");

    Check(ParseConfig("{\"labels\": true}")->labels && !Config{}.labels,
          "option des libelles");
    const std::array<std::wstring_view, 1> on{L"--enable-startup"};
    const std::array<std::wstring_view, 1> off{L"--disable-startup"};
    Check(ParseCommandLine(on).command == Command::EnableStartup &&
              ParseCommandLine(off).command == Command::DisableStartup,
          "demarrage avec Windows");
}

void BackdropTests() {
    // Valeurs par défaut choisies par l'utilisateur (30/11/2026).
    Check(Config{}.blur && Config{}.barOpacity == 100 && Config{}.blurRadius == 4 &&
              Config{}.iconSize == 32,
          "fond par defaut");
    const auto clear = ParseConfig("{\"backdrop\": \"clear\", \"barOpacity\": 0}");
    Check(clear && !clear->blur && clear->barOpacity == 0, "barre transparente");
    const auto aero = ParseConfig("{\"backdrop\": \"blur\", \"barOpacity\": 100}");
    Check(aero && aero->blur && aero->barOpacity == 100, "verre Aero");
    const auto odd = ParseConfig("{\"backdrop\": \"autre\", \"barOpacity\": 250}");
    Check(odd && odd->blur && odd->barOpacity == 100, "valeurs inconnues ou hors bornes");
}

void FullscreenTests() {
    const Rect screen{0, 0, 1920, 1080};
    Check(Covers(screen, screen) && Covers({-8, -8, 1928, 1088}, screen),
          "plein ecran, bords compris");
    Check(!Covers({0, 0, 1920, 1030}, screen), "fenetre agrandie : zone de travail seule");
    Check(!Covers({1920, 0, 3840, 1080}, screen), "plein ecran sur un autre ecran");
    Check(!Covers(screen, Rect{}), "ecran vide");

    // Alt+Tab : comme la barre de Windows, un peu plus tard pour ignorer les passages.
    using enum FullscreenFocus;
    FullscreenLayer layer;
    Check(layer.Update(Game, true, 0) && layer.Update(Game, true, 1000),
          "jeu au premier plan : dessous");
    Check(layer.Update(Other, true, 1100) && layer.Update(Other, true, 1390),
          "autre application devant depuis un instant : encore dessous");
    Check(!layer.Update(Other, true, 1400) && !layer.Update(Other, true, 60000),
          "Alt+Tab : au-dessus, et le reste");
    Check(layer.Update(Game, true, 60100) && layer.Update(Game, true, 60700),
          "retour au jeu : dessous tout de suite");
    // Un jeu cede la main un instant pendant un chargement.
    Check(layer.Update(Other, true, 60800) && layer.Update(Game, true, 61000) &&
              layer.Update(Other, true, 61100) && layer.Update(Other, true, 61300) &&
              layer.Update(Game, true, 61350),
          "passages brefs : toujours dessous");
    Check(layer.Update(Game, true, 62000) && layer.Update(Neutral, true, 62100) &&
              layer.Update(Neutral, true, 90000),
          "autre fenetre du jeu, ou aucune : dessous");
    // Nos propres fenetres ne changent rien non plus une fois la barre revenue.
    Check(layer.Update(Other, true, 90100) && !layer.Update(Other, true, 90400) &&
              !layer.Update(Neutral, true, 90500),
          "menu de la barre ouvert apres Alt+Tab : au-dessus");

    // Menu Demarrer depuis le jeu : tout de suite, puis l'application lancee.
    FullscreenLayer menu;
    Check(menu.Update(Game, true, 0) && menu.Update(Game, true, 1000) &&
              !menu.Update(StartMenu, true, 1100),
          "menu Demarrer : au-dessus tout de suite");
    Check(menu.Update(Game, true, 1200) && !menu.Update(Other, true, 1300),
          "bref retour au jeu a la fermeture du menu, puis l'application");
    Check(menu.Update(Game, true, 2000) && menu.Update(Game, true, 2600) &&
              menu.Update(Other, true, 2700),
          "vrai retour au jeu : la regle repart de zero");
    Check(!menu.Update(Other, false, 2800) && !menu.Update(Neutral, false, 9000),
          "jeu ferme ou reduit : au-dessus");
    Check(!menu.Update(Neutral, false, 9100) && menu.Update(Game, false, 9200),
          "un jeu s'ouvre : dessous");
}

void WallpaperTests() {
    const auto sharp = ParseConfig("{\"blurRadius\": 0}");
    const auto huge = ParseConfig("{\"blurRadius\": 500}");
    const auto wrong = ParseConfig("{\"blurRadius\": \"fort\"}");
    Check(sharp && sharp->blurRadius == 0 && huge && huge->blurRadius == 64 && wrong &&
              wrong->blurRadius == 4,
          "rayon du flou");
    Check(DefaultConfigText().find("\"blurRadius\": 4") != std::string::npos,
          "rayon dans la configuration par defaut");

    const Rect screen{0, 0, 1920, 1080};
    using enum WallpaperFit;
    // Image 4K : simple rÃ©duction de moitiÃ©, quel que soit l'ajustement proche.
    Check(PlaceWallpaper(Fill, 3840, 2160, screen, screen) == screen &&
              PlaceWallpaper(Fit, 3840, 2160, screen, screen) == screen,
          "image de meme proportion");
    // Image plus haute que l'Ã©cran : Fill dÃ©borde en haut et en bas, Fit laisse
    // des bandes Ã  gauche et Ã  droite.
    Check(PlaceWallpaper(Fill, 1000, 1000, screen, screen) == Rect{0, -420, 1920, 1500},
          "remplir une image carree");
    Check(PlaceWallpaper(Fit, 1000, 1000, screen, screen) == Rect{420, 0, 1500, 1080},
          "ajuster une image carree");
    // Image plus large : l'inverse.
    Check(PlaceWallpaper(Fill, 4000, 1000, screen, screen) == Rect{-1200, 0, 3120, 1080},
          "remplir une image large");
    Check(PlaceWallpaper(Fit, 4000, 1000, screen, screen) == Rect{0, 300, 1920, 780},
          "ajuster une image large");
    Check(PlaceWallpaper(Stretch, 640, 480, screen, screen) == screen, "etirer");
    Check(PlaceWallpaper(Center, 640, 480, screen, screen) == Rect{640, 300, 1280, 780} &&
              PlaceWallpaper(Center, 2560, 1440, screen, screen) ==
                  Rect{-320, -180, 2240, 1260},
          "centrer");
    Check(PlaceWallpaper(Tile, 100, 50, Rect{1920, 0, 3840, 1080}, screen) ==
              Rect{1920, 0, 2020, 50},
          "mosaique depuis le coin de l'ecran");
    const Rect both{-1920, 0, 1920, 1080};
    Check(PlaceWallpaper(Span, 3840, 1080, screen, both) == both, "etendre sur deux ecrans");
    Check(PlaceWallpaper(Fill, 0, 0, screen, screen) == screen, "image vide");

}

void SettingsTests() {
    // Réglages réécrits ; épingles, clés inconnues et ordre gardés.
    const std::string_view existing =
        "{\"inconnue\": 7, \"backdrop\": \"clear\", \"pins\": "
        "[{\"name\": \"Bloc\", \"target\": \"C:\\\\notepad.exe\"}]}";
    Config settings;
    settings.barHeight = 52;
    settings.blur = true;
    settings.blurRadius = 9;
    settings.color = 0x2F8FFBu;
    settings.labels = true;
    const std::optional<std::string> text = ReplaceSettings(existing, settings);
    const std::optional<Config> back = text ? ParseConfig(*text) : std::nullopt;
    Check(back && back->barHeight == 52 && back->blur && back->blurRadius == 9 &&
              back->color == 0x2F8FFBu && back->labels && back->pins.size() == 1 &&
              back->pins[0].name == L"Bloc",
          "reglages reecrits, epingles gardees");
    Check(text && text->find("\"inconnue\": 7") != std::string::npos &&
              text->find("\"inconnue\"") < text->find("\"backdrop\""),
          "cle inconnue et ordre gardes");
    Check(!ReplaceSettings("pas du json", settings), "fichier invalide non ecrase");

    Config openShell;
    openShell.openShellColor = true;
    Check(ColorSetting(openShell) == "openshell" && ColorSetting(Config{}) == "auto" &&
              ColorSetting(settings) == "#2F8FFB",
          "valeur de color");
    // Aller-retour complet des valeurs par défaut.
    const std::optional<std::string> defaults = ReplaceSettings("", Config{});
    Check(defaults && ParseConfig(*defaults) == Config{}, "aller-retour par defaut");
}

void ExampleConfigTests() {
    std::ifstream file(SEVENTASKBAR_EXAMPLE_CONFIG, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    std::erase(text, '\r');  // fins de ligne de Windows à l'extraction
    Check(!text.empty(), "config.example.json lisible");
    Check(text == DefaultConfigText(),
          "config.example.json identique a la configuration par defaut");
}

void StartButtonTests() {
    Check(Config{}.openShellButton, "image d'Open-Shell par defaut");
    const auto orb = ParseConfig("{\"startButton\": \"orb\"}");
    const auto odd = ParseConfig("{\"startButton\": \"autre\"}");
    Check(orb && !orb->openShellButton && odd && odd->openShellButton, "cle startButton");
    Check(DefaultConfigText().find("\"startButton\": \"auto\"") != std::string::npos,
          "startButton dans la configuration par defaut");

    // Format d'Open-Shell : 66x198, trois états de 66x66.
    Check(StartButtonFrame(66, 198, 0) == Rect{0, 0, 66, 66} &&
              StartButtonFrame(66, 198, 1) == Rect{0, 66, 66, 132} &&
              StartButtonFrame(66, 198, 2) == Rect{0, 132, 66, 198},
          "trois etats empiles");
    Check(StartButtonFrame(66, 198, 7) == Rect{0, 132, 66, 198}, "etat hors bornes");
    Check(StartButtonFrame(40, 41, 1) == Rect{0, 0, 40, 41}, "image d'un seul tenant");
    Check(StartButtonFrame(0, 0, 0) == Rect{}, "image vide");

    Check(FitStartButton(40, 40, 70, 50) == Size{40, 40}, "taille d'origine");
    // L'orbe d'Open-Shell à 125 % : 66 px sur une barre de 50, gardé tel quel.
    Check(FitStartButton(66, 66, 70, 50) == Size{66, 66}, "marge transparente admise");
    Check(FitStartButton(90, 90, 100, 50) == Size{66, 66}, "reduite a la hauteur");
    Check(FitStartButton(120, 40, 60, 50) == Size{60, 20}, "reduite a la largeur");
    Check(FitStartButton(66, 66, 0, 50) == Size{}, "zone vide");
    Check(StartButtonCenter(59, 96) == 27.0f && StartButtonCenter(118, 192) == 54.0f &&
              StartButtonCenter(0, 96) == 0.0f,
          "bouton Demarrer a sa place, comme sous Windows 7");
}

void VolumeSampleTests() {
    Check(ChooseVolumeSample(L"C:\\Windows\\media\\Windows Background.wav") ==
              VolumeSample::Ding,
          "son d'origine de Windows 11 : le ding de Windows 7");
    Check(ChooseVolumeSample(L"D:\\WINDOWS\\Media\\WINDOWS BACKGROUND.WAV") ==
                  VolumeSample::Ding &&
              ChooseVolumeSample(L"Windows Background.wav") == VolumeSample::Ding,
          "casse et dossier ignores");
    Check(ChooseVolumeSample(L"") == VolumeSample::System, "sons coupes dans Windows");
    Check(ChooseVolumeSample(L"C:\\Users\\moi\\cloche.wav") == VolumeSample::System &&
              ChooseVolumeSample(L"C:\\Windows\\media\\Windows Foreground.wav") ==
                  VolumeSample::System,
          "son choisi par l'utilisateur");
    Check(ChooseVolumeSample(L"C:\\Windows Background.wav\\") == VolumeSample::System,
          "un dossier n'est pas un son");
    Check(ChooseVolumeSample(std::nullopt) == VolumeSample::System, "reglage illisible");
}

void VolumeKeyTests() {
    Check(VolumeAfterKey(0x26, 50) == 51 && VolumeAfterKey(0x27, 50) == 51 &&
              VolumeAfterKey(0x28, 50) == 49 && VolumeAfterKey(0x25, 50) == 49,
          "fleches : un cran");
    Check(VolumeAfterKey(0x21, 50) == 70 && VolumeAfterKey(0x22, 50) == 30, "pages : vingt");
    Check(VolumeAfterKey(0x24, 50) == 100 && VolumeAfterKey(0x23, 50) == 0, "debut et fin");
    // Le son est joue meme quand la touche ne change rien.
    Check(VolumeAfterKey(0x24, 100).has_value() && VolumeAfterKey(0x26, 100).has_value(),
          "touche de reglage a la limite");
    // Maj, Ctrl, Tab, Echap, une lettre : ni reglage, ni son.
    for (const unsigned key : {0x10u, 0x11u, 0x09u, 0x1Bu, 0x41u, 0x20u}) {
        Check(!VolumeAfterKey(key, 50), "autre touche : rien");
    }
}

void CaptureWatchTests() {
    CloseDelay delay(500);
    Check(!delay.Observe(true, true, 0) && !delay.deadline(), "capture utile gardee");
    Check(!delay.Observe(false, true, 1000) && delay.deadline() == 1500, "inutile : on attend");
    Check(!delay.Observe(false, true, 1499) && delay.Observe(false, true, 1500),
          "fermee apres le delai");
    // Elle redevient utile avant : tout repart de zero.
    CloseDelay back(500);
    Check(!back.Observe(false, true, 0) && !back.Observe(true, true, 400) && !back.deadline() &&
              !back.Observe(false, true, 600) && !back.Observe(false, true, 1099) &&
              back.Observe(false, true, 1100),
          "revenue avant le delai");
    // Son programme s'arrete pendant l'attente : le delai repart, une seule fois.
    CloseDelay gone(500);
    Check(!gone.Observe(false, true, 0) && !gone.Observe(false, false, 499) &&
              gone.deadline() == 999 && !gone.Observe(false, false, 500) &&
              !gone.Observe(false, false, 998) && gone.Observe(false, false, 999),
          "programme arrete pendant l'attente");
    CloseDelay late(500);
    Check(!late.Observe(false, true, 0) && !late.Observe(false, false, 500) &&
              late.Observe(false, false, 1000),
          "programme arrete juste a l'echeance");

    using Action = StallWatch::Action;
    StallWatch stall(5000, 1);
    Check(stall.Observe(0, 100000) == Action::None, "fil au repos");
    Check(stall.Observe(1000, 5999) == Action::None, "appel lent");
    Check(stall.Observe(1000, 6000) == Action::Restart, "appel bloque : autre fil");
    Check(stall.Observe(0, 6001) == Action::None, "nouveau fil au repos");
    Check(stall.Observe(7000, 12000) == Action::GiveUp, "une fois de trop : on renonce");
}

void NativeSurfaceTests() {
    // Relevé sur Windows 11 (build 26300) le 31/12/2026.
    Check(ClassifyNative(L"explorer.exe", L"Shell_TrayWnd") == NativeSurface::Bar,
          "barre de Windows");
    Check(ClassifyNative(L"ShellHost.exe", L"ControlCenterWindow") ==
              NativeSurface::QuickSettings,
          "reglages rapides");
    Check(ClassifyNative(L"ShellExperienceHost.exe", L"Windows.UI.Core.CoreWindow") ==
              NativeSurface::Notifications,
          "calendrier et notifications");
    Check(ClassifyNative(L"explorer.exe", L"TopLevelWindowForOverflowXamlIsland") ==
              NativeSurface::Menu,
          "icones cachees de Windows");
    Check(ClassifyNative(L"Explorer.EXE", L"Xaml_WindowedPopupClass") == NativeSurface::Menu,
          "menu de la barre, casse du programme ignoree");
    Check(ClassifyNative(L"Discord.exe", L"#32768") == NativeSurface::AppMenu,
          "menu d'une icone d'application");
    Check(ClassifyNative(L"explorer.exe", L"CabinetWClass") == NativeSurface::None,
          "fenetre de dossier");
    // L'hote des icones de 7taskbar porte la meme classe que la barre de Windows.
    Check(ClassifyNative(L"7taskbar.exe", L"Shell_TrayWnd") == NativeSurface::None,
          "notre propre fenetre");
    Check(ClassifyNative(L"SearchApp.exe", L"Windows.UI.Core.CoreWindow") ==
              NativeSurface::None,
          "autre application");
    Check(ClassifyNative(L"", L"") == NativeSurface::None, "fenetre disparue");
    Check(IsNativeMenu(NativeSurface::QuickSettings) && IsNativeMenu(NativeSurface::Notifications) &&
              IsNativeMenu(NativeSurface::Menu) && !IsNativeMenu(NativeSurface::Bar) &&
              !IsNativeMenu(NativeSurface::AppMenu) && !IsNativeMenu(NativeSurface::None),
          "menus de Windows");
}

void HideButtonTests() {
    // Mesure a 100 % : barre de 1032 a 1080, zone de droite a partir de 1598.
    const Rect bar{0, 1032, 1920, 1080};
    Check(PlaceHideButton(bar, 1598, nullptr, 96) == Rect{1490, 1041, 1588, 1071},
          "bouton Masquer a gauche des icones");
    // La barre glisse : le bouton garde sa place par rapport a elle.
    Check(PlaceHideButton({0, 1060, 1920, 1108}, 1598, nullptr, 96) == Rect{1490, 1069, 1588, 1099},
          "bouton pendant le glissement");
    Check(PlaceHideButton({0, 1008, 1920, 1080}, 1437, nullptr, 144) == Rect{1275, 1021, 1422, 1066},
          "bouton a 150 %");
    const Rect fallback = PlaceHideButton(bar, 1490, nullptr, 96);
    for (const int unknown : {0, 40, 1920, 5000}) {
        const Rect place = PlaceHideButton(bar, unknown, nullptr, 96);
        Check(place.right == 1490 && place.left == 1392, "zone de droite introuvable");
    }
    Check(fallback.right == 1480, "position lue suivie");
    // Un menu ouvert : en languette sur le bord, a gauche du menu.
    const Rect settings{1536, 0, 1920, 1032};
    Check(PlaceHideButton(bar, 1598, &settings, 96) == Rect{1428, 1008, 1526, 1032},
          "languette a gauche des reglages rapides");
    const Rect hidden{1497, 958, 1731, 1032};
    Check(PlaceHideButton(bar, 1598, &hidden, 96) == Rect{1389, 1008, 1487, 1032},
          "languette a gauche des icones cachees");
    const Rect farRight{1700, 900, 1920, 1032};
    Check(PlaceHideButton(bar, 1598, &farRight, 96) == Rect{1490, 1008, 1588, 1032},
          "menu plus a droite : place habituelle");
    const Rect farLeft{0, 400, 600, 1032};
    Check(PlaceHideButton(bar, 1598, &farLeft, 96).right == 1588, "menu a gauche de l'ecran");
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
    GroupTests();
    PinTests();
    ConfigTests();
    OverflowTests();
    JumpMenuTests();
    HostWatchTests();
    VolumeSampleTests();
    VolumeKeyTests();
    CaptureWatchTests();
    NativeSurfaceTests();
    HideButtonTests();
    HoverIntentTests();
    ThumbnailLayoutTests();
    FlagTests();
    AppBarProtocolTests();
    TrayProtocolTests();
    TrayLimitTests();
    TrayRestoreTests();
    TrayRevisionTests();
    TraySnapshotTests();
    SaveDelayTests();
    WirelessTests();
    CalendarDateTests();
    CalendarModelTests();
    AeroGlassTests();
    BarShadeTests();
    PanelLayoutTests();
    RightZoneTests();
    LanguageTests();
    TrayConfigTests();
    LabelAndStartupTests();
    BackdropTests();
    WallpaperTests();
    FullscreenTests();
    StartButtonTests();
    SettingsTests();
    ExampleConfigTests();
    return failures == 0 ? 0 : 1;
}
