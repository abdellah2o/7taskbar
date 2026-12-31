#include "shell/native_surface.h"

#include <iterator>
#include <string_view>

#include "win/handles.h"

namespace seventaskbar {

NativeSurface NativeSurfaceOf(HWND window) noexcept {
    DWORD process = 0;
    const DWORD thread = window ? GetWindowThreadProcessId(window, &process) : 0;
    if (thread == 0 || process == GetCurrentProcessId()) {
        return NativeSurface::None;
    }
    wchar_t path[MAX_PATH] = {};
    DWORD length = static_cast<DWORD>(std::size(path));
    if (const HANDLE raw = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process)) {
        const UniqueHandle handle(raw);
        if (!QueryFullProcessImageNameW(raw, 0, path, &length)) {
            path[0] = L'\0';
        }
    }
    std::wstring_view program = path;
    program.remove_prefix(program.rfind(L'\\') + 1);  // npos + 1 : rien à retirer
    wchar_t name[96] = {};
    GetClassNameW(window, name, static_cast<int>(std::size(name)));
    const NativeSurface surface = ClassifyNative(program, name);
    if (surface != NativeSurface::None) {
        return surface;
    }
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    return GetGUIThreadInfo(thread, &info) && (info.flags & GUI_POPUPMENUMODE) != 0
               ? NativeSurface::AppMenu
               : NativeSurface::None;
}

bool IsNativeWindow(HWND window) noexcept {
    const NativeSurface surface = NativeSurfaceOf(window);
    return surface == NativeSurface::Bar || IsNativeMenu(surface);
}

RevealFocus RevealFocusOf(HWND window, NativeSurface surface) noexcept {
    if (surface != NativeSurface::None) {
        return RevealFocus::Native;
    }
    return window && IsWindowVisible(window) ? RevealFocus::Outside : RevealFocus::Unknown;
}

bool NativeMenuWatch::Opened() noexcept {
    const HWND window = GetForegroundWindow();
    if (!window || window == last_) {
        return false;
    }
    last_ = window;
    // Le menu d'une icône d'application vient aussi de notre propre panneau.
    return IsNativeWindow(window);
}

}  // namespace seventaskbar
