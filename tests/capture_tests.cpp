// Essais du fil de capture des fenêtres sous la barre, avec un faux Windows : lent, qui
// refuse, ou qui ne répond jamais. Aucune vraie capture : la machine de compilation
// n'en a pas besoin.

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "shell/capture_thread.h"

using namespace seventaskbar;

namespace {

int failures = 0;

void Check(bool condition, const char* name) {
    std::printf("%s  %s\n", condition ? "ok   " : "ECHEC", name);
    std::fflush(stdout);
    if (!condition) {
        ++failures;
    }
}

std::int64_t Now() { return static_cast<std::int64_t>(GetTickCount64()); }

HWND Window(int id) { return reinterpret_cast<HWND>(static_cast<INT_PTR>(id)); }

// État commun aux moteurs, observé par les essais.
struct Fake {
    std::mutex mutex;
    std::multiset<int> opened;
    std::map<int, std::int64_t> closedAt;
    std::set<int> gone;    // fenêtres disparues
    std::set<int> hanging;  // leur fermeture ne revient jamais
    std::atomic<int> engines{0};
    std::atomic<int> alive{0};
    std::atomic<int> released{0};
    std::atomic<bool> refuse{false};
    bool offThread = true;  // aucun appel sur le fil d'interface
    DWORD ui = GetCurrentThreadId();
    HANDLE never = CreateEventW(nullptr, TRUE, FALSE, nullptr);  // libéré à la fin

    int Opened(int id) {
        const std::lock_guard lock(mutex);
        return static_cast<int>(opened.count(id));
    }
    std::int64_t ClosedAt(int id) {
        const std::lock_guard lock(mutex);
        const auto found = closedAt.find(id);
        return found == closedAt.end() ? 0 : found->second;
    }
    void Vanish(int id, bool hang) {
        const std::lock_guard lock(mutex);
        gone.insert(id);
        if (hang) {
            hanging.insert(id);
        }
    }
};

class FakeEngine final : public CaptureEngine {
public:
    explicit FakeEngine(Fake& fake) : fake_(fake) {
        const std::lock_guard lock(fake_.mutex);
        ++fake_.engines;
        ++fake_.alive;
    }
    ~FakeEngine() override {
        const std::lock_guard lock(fake_.mutex);
        --fake_.alive;
    }
    bool Prepare(const SharedGraphics&) override {
        Seen();
        return !fake_.refuse;
    }
    bool Open(HWND window) override {
        Seen();
        const std::lock_guard lock(fake_.mutex);
        fake_.opened.insert(Id(window));
        return true;
    }
    // Chaque fenêtre est unie, de la couleur de son numéro, sur toute la zone.
    bool Grab(HWND window, const Rect& area, CapturedPart& part) override {
        Seen();
        if (part.pixels && part.region == area) {
            return false;
        }
        const auto size = static_cast<std::size_t>(area.right - area.left) *
                          static_cast<std::size_t>(area.bottom - area.top) * 4;
        auto pixels = std::make_shared<std::vector<std::uint8_t>>(
            size, static_cast<std::uint8_t>(Id(window)));
        for (std::size_t i = 3; i < size; i += 4) {
            (*pixels)[i] = 255;
        }
        part.region = area;
        part.pixels = std::move(pixels);
        return true;
    }
    void Close(HWND window) override {
        Seen();
        bool hang = false;
        {
            const std::lock_guard lock(fake_.mutex);
            hang = fake_.hanging.count(Id(window)) != 0;
        }
        if (hang) {
            WaitForSingleObject(fake_.never, INFINITE);
        }
        const std::lock_guard lock(fake_.mutex);
        fake_.closedAt[Id(window)] = Now();
    }
    void Release() override {
        const std::lock_guard lock(fake_.mutex);
        ++fake_.released;
    }
    bool Exists(HWND window) const override {
        const std::lock_guard lock(fake_.mutex);
        return fake_.gone.count(Id(window)) == 0;
    }

private:
    static int Id(HWND window) { return static_cast<int>(reinterpret_cast<INT_PTR>(window)); }
    void Seen() {
        const std::lock_guard lock(fake_.mutex);
        fake_.offThread = fake_.offThread && GetCurrentThreadId() != fake_.ui;
    }

    Fake& fake_;
};

constexpr Rect kArea{0, 0, 4, 2};
constexpr std::int64_t kCloseDelay = 200;
constexpr std::int64_t kStall = 400;

// Un fil d'interface : appelle la capture comme la barre, et mesure sa propre attente.
struct Interface {
    Fake& fake;
    std::vector<std::wstring> reports;
    std::int64_t longest = 0;
    std::unique_ptr<WindowCapturer> capturer;

    explicit Interface(Fake& f) : fake(f) {
        WindowCapturer::Timing timing;
        timing.closeDelay = kCloseDelay;
        timing.stallLimit = kStall;
        timing.restarts = 2;
        capturer = std::make_unique<WindowCapturer>(
            [&f]() -> std::unique_ptr<CaptureEngine> { return std::make_unique<FakeEngine>(f); },
            [this](std::wstring_view line) { reports.emplace_back(line); }, timing);
    }
    void Timed(const std::function<void()>& call) {
        const std::int64_t start = Now();
        call();
        longest = std::max(longest, Now() - start);
    }
    // Une image toutes les 10 ms, comme la barre, jusqu'à ce que `done` soit vrai.
    bool Until(const std::vector<int>& ids, const std::function<bool()>& done,
               std::int64_t limit = 5000) {
        std::vector<HWND> windows;
        for (const int id : ids) {
            windows.push_back(Window(id));
        }
        for (const std::int64_t end = Now() + limit; Now() < end;) {
            Timed([&] {
                if (windows.empty()) {
                    capturer->Stop();
                } else {
                    capturer->Update(windows, kArea, {});
                }
            });
            if (done()) {
                return true;
            }
            Sleep(10);
        }
        return false;
    }
    // Couleur vue sous la barre ; 7 : le fond d'écran seul.
    int Color() const {
        WallpaperStrip strip;
        strip.area = kArea;
        strip.pixels.assign(static_cast<std::size_t>(4 * 2 * 4), 7);
        capturer->Compose(strip);
        return strip.pixels.front();
    }
    bool Shows(const std::vector<int>& ids, int color) {
        return Until(ids, [&] { return Color() == color; });
    }
};

void ImageTests() {
    Fake fake;
    Interface ui(fake);
    Check(ui.capturer->available(), "disponible avant tout appel");
    Check(ui.Shows({1, 2}, 1), "la fenetre du dessus se voit");
    Check(ui.Shows({2, 1}, 2), "ordre des fenetres change");
    Check(ui.Until({2}, [&] { return ui.Color() == 2; }) && fake.Opened(1) == 1,
          "fenetre qui n'est plus demandee");
    Check(fake.ClosedAt(1) == 0, "sa capture n'est pas fermee aussitot");
    // Elle revient avant le délai : même capture.
    Check(ui.Shows({1, 2}, 1) && fake.Opened(1) == 1, "elle revient : capture gardee");
    const std::int64_t left = Now();
    Check(ui.Until({2}, [&] { return fake.ClosedAt(1) != 0; }) &&
              fake.ClosedAt(1) - left >= kCloseDelay - 20,
          "partie pour de bon : fermee apres le delai");
    Check(ui.Until({}, [&] { return fake.ClosedAt(2) != 0; }) && ui.Color() == 7,
          "plus rien sous la barre : fond d'ecran, capture fermee");
    Check(ui.Until({}, [&] { return fake.released == 1; }), "peripherique rendu");
    Check(ui.Shows({3}, 3), "une fenetre repasse dessous");
    ui.capturer.reset();
    Check(fake.alive == 0, "fil termine avec la barre");
    Check(fake.offThread, "aucun appel a Windows sur le fil d'interface");
    Check(ui.reports.empty(), "rien au journal");
}

void VanishedTests() {
    Fake fake;
    Interface ui(fake);
    Check(ui.Shows({1}, 1), "fenetre capturee");
    ui.Until({}, [] { return true; });
    Sleep(kCloseDelay / 2);
    // Le programme est arrêté pendant l'attente : le délai repart.
    fake.Vanish(1, false);
    Sleep(kCloseDelay / 2 + 40);
    Check(fake.ClosedAt(1) == 0, "programme arrete pendant l'attente : on attend encore");
    Check(ui.Until({}, [&] { return fake.ClosedAt(1) != 0; }), "puis la capture est fermee");
}

void StallTests() {
    Fake fake;
    {
        Interface ui(fake);
        Check(ui.Shows({1, 2}, 1), "deux fenetres capturees");
        fake.Vanish(1, true);
        // La fermeture de la première ne reviendra jamais.
        Check(ui.Shows({2}, 2), "la fenetre arretee disparait tout de suite");
        Check(ui.Until({2}, [&] { return fake.engines == 2; }), "fil bloque : un autre le remplace");
        Check(ui.Shows({2}, 2) && ui.capturer->available(), "l'effet revient");
        Check(ui.reports.size() == 1 &&
                  ui.reports[0].find(L"fermeture d'une capture") != std::wstring::npos,
              "une ligne au journal, avec l'appel bloque");

        // Même blocage alors que plus rien ne passe sous la barre.
        fake.Vanish(2, true);
        Check(ui.Until({}, [&] { return ui.reports.size() == 2; }),
              "blocage vu sans fenetre sous la barre");
        Check(ui.Shows({3}, 3) && fake.engines == 3, "deuxieme remplacement");

        // Une fois de trop : la barre renonce, et continue.
        fake.Vanish(3, true);
        Check(ui.Until({4}, [&] { return !ui.capturer->available(); }), "la barre renonce");
        Check(ui.Color() == 7 && ui.reports.size() == 3, "fond d'ecran seul");
        ui.Until({4}, [] { return false; }, 100);
        Check(fake.engines == 3 && !ui.capturer->available(), "plus aucun fil demarre");
        std::printf("       attente la plus longue du fil d'interface : %lld ms\n", ui.longest);
        Check(ui.longest < 100, "le fil d'interface n'a jamais attendu");
    }
    {
        Fake last;
        Interface ui(last);
        ui.Shows({1}, 1);
        last.Vanish(1, true);
        ui.Until({}, [] { return false; }, kCloseDelay + 100);
        const std::int64_t start = Now();
        ui.capturer.reset();
        Check(Now() - start < 1000, "barre fermee pendant un blocage : sans attendre");
        SetEvent(last.never);
        Sleep(100);  // le fil abandonné se termine avant que `last` disparaisse
        Check(last.alive == 0, "fil revenu : il se termine seul");
    }
    SetEvent(fake.never);
    for (int i = 0; i < 100 && fake.alive != 0; ++i) {
        Sleep(10);
    }
    Check(fake.alive == 0, "fils abandonnes revenus : termines seuls");
}

void RefusalTests() {
    Fake fake;
    fake.refuse = true;
    Interface ui(fake);
    Check(ui.Until({1}, [&] { return !ui.capturer->available(); }) && ui.Color() == 7,
          "capture refusee par Windows : fond d'ecran");
    ui.Until({}, [&] { return fake.released == 1; });
    fake.refuse = false;
    Check(ui.Shows({1}, 1) && ui.capturer->available(), "acceptee ensuite");
}

}  // namespace

int main() {
    ImageTests();
    VanishedTests();
    StallTests();
    RefusalTests();
    std::printf("%d échec(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
