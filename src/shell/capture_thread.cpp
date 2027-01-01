#include "shell/capture_thread.h"

#include <roapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "core/wallpaper_layout.h"

namespace seventaskbar {
namespace {

// Au-delà, les fenêtres les plus basses sont ignorées (masquées par les autres).
constexpr std::size_t kMaxWindows = 8;
// À la fermeture de la barre, le fil a ce temps pour finir ; sinon on part sans lui.
constexpr DWORD kExitWaitMs = 300;

std::int64_t Now() noexcept { return static_cast<std::int64_t>(GetTickCount64()); }

enum class Step { Idle, Open, Read, Close };

const wchar_t* Describe(Step step) noexcept {
    switch (step) {
        case Step::Open:
            return L"ouverture d'une capture";
        case Step::Read:
            return L"lecture d'une image";
        case Step::Close:
            return L"fermeture d'une capture";
        default:
            return L"appel inconnu";
    }
}

struct Request {
    std::vector<HWND> windows;
    Rect area;
    SharedGraphics graphics;
};

}  // namespace

struct WindowCapturer::Shared {
    std::mutex mutex;
    std::condition_variable wake;
    // Protégés par `mutex`.
    Request request;
    bool pending = false;
    bool quit = false;
    bool refused = false;
    std::uint64_t version = 0;
    std::shared_ptr<const std::vector<CapturedPart>> parts;
    // Lus sans verrou : début de l'appel en cours, 0 si le fil attend.
    std::atomic<std::int64_t> busySince{0};
    std::atomic<Step> step{Step::Idle};

    // Avant chaque appel qui peut ne pas revenir : le délai repart à zéro.
    void Begin(Step next) noexcept {
        step = next;
        busySince = Now();
    }
};

WindowCapturer::WindowCapturer(EngineFactory factory, Report report)
    : WindowCapturer(std::move(factory), std::move(report), Timing{}) {}

WindowCapturer::WindowCapturer(EngineFactory factory, Report report, const Timing& timing)
    : factory_(std::move(factory)),
      report_(std::move(report)),
      timing_(timing),
      stall_(timing.stallLimit, timing.restarts) {}

WindowCapturer::~WindowCapturer() {
    if (!thread_.joinable()) {
        return;
    }
    {
        const std::lock_guard lock(shared_->mutex);
        shared_->quit = true;
    }
    shared_->wake.notify_one();
    if (WaitForSingleObject(thread_.native_handle(), kExitWaitMs) == WAIT_OBJECT_0) {
        thread_.join();
    } else {
        thread_.detach();  // bloqué dans Windows : il disparaîtra avec le programme
    }
}

bool WindowCapturer::Start() noexcept {
    if (thread_.joinable()) {
        return true;
    }
    if (gaveUp_) {
        return false;
    }
    try {
        shared_ = std::make_shared<Shared>();
        seen_ = 0;
        thread_ = std::thread(&WindowCapturer::Run, shared_, factory_, timing_.closeDelay);
        return true;
    } catch (...) {
        shared_.reset();
        return false;
    }
}

void WindowCapturer::Abandon() noexcept {
    {
        const std::lock_guard lock(shared_->mutex);
        shared_->quit = true;  // s'il revient un jour, il se termine seul
    }
    thread_.detach();
    shared_.reset();
    parts_.reset();
}

bool WindowCapturer::CheckStall() noexcept {
    if (!thread_.joinable()) {
        return false;
    }
    const StallWatch::Action action = stall_.Observe(shared_->busySince.load(), Now());
    if (action == StallWatch::Action::None) {
        return true;
    }
    const Step step = shared_->step.load();
    gaveUp_ = action == StallWatch::Action::GiveUp;
    Abandon();
    try {
        if (report_) {
            report_(std::wstring(L"Fenêtres sous la barre : Windows ne répond plus (") +
                    Describe(step) +
                    (gaveUp_ ? L"), fond d'écran seul jusqu'à la prochaine relance"
                             : L"), nouveau fil de capture"));
        }
    } catch (...) {
    }
    return false;
}

void WindowCapturer::Send(const std::vector<HWND>& windows, const Rect& area,
                          const SharedGraphics& graphics) {
    Request request{windows, area, graphics};
    {
        const std::lock_guard lock(shared_->mutex);
        std::swap(shared_->request, request);  // la demande d'avant n'a plus d'intérêt
        shared_->pending = true;
    }
    shared_->wake.notify_one();
}

bool WindowCapturer::Update(const std::vector<HWND>& windows, const Rect& area,
                            const SharedGraphics& graphics) noexcept {
    try {
        CheckStall();
        if (!Start()) {
            available_ = false;
            return false;
        }
        const std::vector<HWND> wanted(
            windows.begin(), windows.begin() + static_cast<std::ptrdiff_t>(
                                                   std::min(windows.size(), kMaxWindows)));
        Send(wanted, area, graphics);
        bool changed = wanted != order_;
        order_ = wanted;
        const std::lock_guard lock(shared_->mutex);
        available_ = !shared_->refused;
        if (shared_->version != seen_) {
            seen_ = shared_->version;
            parts_ = shared_->parts;
            changed = true;
        }
        return changed;
    } catch (...) {
        return false;
    }
}

void WindowCapturer::Stop() noexcept {
    // Appelée plusieurs fois par seconde tant que rien ne passe sous la barre.
    if (CheckStall() && !order_.empty()) {
        try {
            Send({}, {}, {});
        } catch (...) {
        }
    }
    order_.clear();
    parts_.reset();
}

void WindowCapturer::Compose(WallpaperStrip& strip) const {
    if (!parts_) {
        return;
    }
    const int stride = strip.width() * 4;
    // De la plus basse à la plus haute : les plus hautes recouvrent les autres. Une
    // fenêtre que la barre ne demande plus disparaît tout de suite, même si sa capture
    // n'est pas encore fermée.
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
        const auto found = std::find_if(parts_->begin(), parts_->end(),
                                        [&](const CapturedPart& p) { return p.window == *it; });
        if (found == parts_->end() || !found->pixels) {
            continue;
        }
        const Rect& region = found->region;
        const std::vector<std::uint8_t>& pixels = *found->pixels;
        const Rect part = Intersect(region, strip.area);
        const int width = region.right - region.left;
        if (part.right <= part.left ||
            pixels.size() < static_cast<std::size_t>(width) * 4 *
                                static_cast<std::size_t>(region.bottom - region.top)) {
            continue;
        }
        for (int y = part.top; y < part.bottom; ++y) {
            const std::uint8_t* source =
                pixels.data() + (static_cast<std::size_t>(y - region.top) * width +
                                 static_cast<std::size_t>(part.left - region.left)) *
                                    4;
            std::uint8_t* target = strip.pixels.data() +
                                   static_cast<std::size_t>(y - strip.area.top) * stride +
                                   static_cast<std::size_t>(part.left - strip.area.left) * 4;
            for (int x = part.left; x < part.right; ++x, source += 4, target += 4) {
                // Alpha prémultiplié (coins arrondis transparents).
                const unsigned alpha = source[3];
                for (int c = 0; c < 3; ++c) {
                    target[c] = static_cast<std::uint8_t>(
                        source[c] + (target[c] * (255u - alpha) + 127u) / 255u);
                }
            }
        }
    }
}

// --- Fil de capture ---

void WindowCapturer::Run(std::shared_ptr<Shared> shared, EngineFactory factory,
                         std::int64_t closeDelay) noexcept {
    SetThreadDescription(GetCurrentThread(), L"Capture des fenêtres");
    const HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
    try {
        struct Open {
            CloseDelay delay;
            CapturedPart part;
        };
        const std::unique_ptr<CaptureEngine> engine = factory();
        std::map<HWND, Open> captures;
        Request request;
        enum class Ready { Unknown, Yes, No } ready = Ready::Unknown;
        for (;;) {
            std::optional<std::int64_t> deadline;
            for (const auto& [window, capture] : captures) {
                if (const auto next = capture.delay.deadline();
                    next && (!deadline || *next < *deadline)) {
                    deadline = next;
                }
            }
            bool fresh = false;
            {
                std::unique_lock lock(shared->mutex);
                shared->step = Step::Idle;
                shared->busySince = 0;
                const auto called = [&] { return shared->pending || shared->quit; };
                if (deadline) {
                    shared->wake.wait_for(
                        lock,
                        std::chrono::milliseconds(std::max<std::int64_t>(1, *deadline - Now())),
                        called);
                } else {
                    shared->wake.wait(lock, called);
                }
                if (shared->quit) {
                    break;
                }
                fresh = std::exchange(shared->pending, false);
                if (fresh) {
                    request = std::exchange(shared->request, Request{});
                }
            }

            bool changed = false;
            if (fresh && !request.windows.empty() && ready == Ready::Unknown) {
                shared->Begin(Step::Open);
                ready = engine->Prepare(request.graphics) ? Ready::Yes : Ready::No;
                const std::lock_guard lock(shared->mutex);
                shared->refused = ready == Ready::No;
            }
            request.graphics = {};
            // Les captures inutiles d'abord, chacune son délai.
            for (auto it = captures.begin(); it != captures.end();) {
                const bool wanted = std::find(request.windows.begin(), request.windows.end(),
                                              it->first) != request.windows.end();
                if (it->second.delay.Observe(wanted, engine->Exists(it->first), Now())) {
                    shared->Begin(Step::Close);
                    engine->Close(it->first);
                    it = captures.erase(it);
                    changed = true;
                } else {
                    ++it;
                }
            }
            if (fresh && ready == Ready::Yes) {
                for (const HWND window : request.windows) {
                    auto found = captures.find(window);
                    if (found == captures.end()) {
                        shared->Begin(Step::Open);
                        if (!engine->Open(window)) {
                            continue;  // capture refusée : la fenêtre n'apparaîtra pas
                        }
                        found = captures.emplace(window, Open{CloseDelay(closeDelay), {}}).first;
                        found->second.part.window = window;
                    }
                    shared->Begin(Step::Read);
                    changed = engine->Grab(window, request.area, found->second.part) || changed;
                }
            }
            if (captures.empty() && request.windows.empty() && ready != Ready::Unknown) {
                engine->Release();
                ready = Ready::Unknown;
            }
            if (changed) {
                auto parts = std::make_shared<std::vector<CapturedPart>>();
                for (const auto& [window, capture] : captures) {
                    parts->push_back(capture.part);
                }
                const std::lock_guard lock(shared->mutex);
                shared->parts = std::move(parts);
                ++shared->version;
            }
        }
        // Barre fermée : le moteur ferme ce qui reste en partant.
        shared->Begin(Step::Close);
    } catch (...) {
        const std::lock_guard lock(shared->mutex);
        shared->refused = true;
    }
    if (SUCCEEDED(apartment)) {
        RoUninitialize();
    }
    shared->busySince = 0;
}

}  // namespace seventaskbar
