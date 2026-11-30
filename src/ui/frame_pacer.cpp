#include "ui/frame_pacer.h"

namespace seventaskbar {

bool FramePacer::Start(HWND target, UINT message, double hz) noexcept {
    if (hz <= 0.0) {
        return false;
    }
    if (running() && hz == hz_) {
        return true;
    }
    Stop();
    stop_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_) {
        return false;
    }
    pending_ = false;
    hz_ = hz;
    try {
        thread_ = std::thread(&FramePacer::Run, this, target, message, hz);
    } catch (...) {
        CloseHandle(stop_);
        stop_ = nullptr;
        return false;
    }
    return true;
}

void FramePacer::Stop() noexcept {
    if (thread_.joinable()) {
        SetEvent(stop_);
        thread_.join();
    }
    if (stop_) {
        CloseHandle(stop_);
        stop_ = nullptr;
    }
    hz_ = 0.0;
}

void FramePacer::Run(HWND target, UINT message, double hz) noexcept {
    // Minuteur haute résolution (Windows 10 1803 et suivants), sinon ordinaire.
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr,
                                          CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                          TIMER_ALL_ACCESS);
    if (!timer) {
        timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    }
    if (!timer) {
        return;
    }
    LARGE_INTEGER frequency{};
    LARGE_INTEGER start{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&start);
    const double period = static_cast<double>(frequency.QuadPart) / hz;  // en tops
    long long tick = 0;
    const HANDLE handles[] = {stop_, timer};
    for (;;) {
        // Échéances absolues : pas de dérive d'une image à l'autre.
        ++tick;
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const double due = static_cast<double>(start.QuadPart) + period * static_cast<double>(tick);
        if (due < static_cast<double>(now.QuadPart)) {
            // En retard (machine occupée) : on repart de maintenant.
            start = now;
            tick = 0;
            continue;
        }
        // Délai relatif, en unités de 100 ns, négatif.
        LARGE_INTEGER wait{};
        wait.QuadPart = -static_cast<long long>((due - static_cast<double>(now.QuadPart)) *
                                                10'000'000.0 /
                                                static_cast<double>(frequency.QuadPart));
        if (wait.QuadPart == 0) {
            wait.QuadPart = -1;
        }
        if (!SetWaitableTimer(timer, &wait, 0, nullptr, nullptr, FALSE)) {
            break;
        }
        if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) {
            break;  // arrêt demandé, ou erreur
        }
        if (!pending_.exchange(true)) {
            if (!PostMessageW(target, message, 0, 0)) {
                pending_ = false;
            }
        }
    }
    CloseHandle(timer);
}

}  // namespace seventaskbar
