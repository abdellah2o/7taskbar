#include "ui/task_list.h"

#include <algorithm>
#include <utility>

#include "core/tasks.h"

namespace seventaskbar {
namespace {

std::vector<HWND> WindowsOf(const std::vector<Task>& tasks) {
    std::vector<HWND> windows;
    windows.reserve(tasks.size());
    for (const Task& task : tasks) {
        windows.push_back(task.window);
    }
    return windows;
}

}  // namespace

// Applications empaquetées : image du dossier des applications. Les autres :
// icône de la fenêtre. En dernier recours : icône de l'exécutable.
bool TaskList::LoadIcon(Task& task, int iconSize) {
    const HICON windowIcon = task.packaged ? nullptr : QueryWindowIcon(task.window);
    if (windowIcon) {
        if (windowIcon == task.sourceIcon && task.icon) {
            return false;
        }
        if (IconPtr image = icons_.FromIcon(windowIcon)) {
            task.icon = std::move(image);
            task.sourceIcon = windowIcon;
            return true;
        }
    }
    if (task.icon) {
        return false;  // on garde ce qu'on a
    }

    const WindowIdentity identity = IdentifyWindow(task.window);
    task.packaged = identity.packaged;
    if (!identity.appUserModelId.empty()) {
        task.icon = icons_.FromShellItem(
            L"shell:AppsFolder\\" + identity.appUserModelId, iconSize);
    }
    if (!task.icon && identity.packaged) {
        task.icon = icons_.FromIcon(QueryWindowIcon(task.window));
    }
    if (!task.icon && !identity.executablePath.empty()) {
        task.icon = icons_.FromShellItem(identity.executablePath, iconSize);
    }
    return task.icon != nullptr;
}

bool TaskList::Refresh(int iconSize) {
    const std::vector<HWND> before = WindowsOf(tasks_);
    const std::vector<HWND> after = SyncOrder(before, enumerator_.TaskbarWindows());

    bool changed = after != before;
    if (changed) {
        std::vector<Task> next;
        next.reserve(after.size());
        for (const HWND window : after) {
            const auto known =
                std::find_if(tasks_.begin(), tasks_.end(),
                             [window](const Task& t) { return t.window == window; });
            if (known != tasks_.end()) {
                next.push_back(std::move(*known));
            } else {
                Task task;
                task.window = window;
                LoadIcon(task, iconSize);
                next.push_back(std::move(task));
            }
        }
        tasks_ = std::move(next);
    }
    // Certaines fenêtres ne sont identifiables qu'après leur apparition.
    for (Task& task : tasks_) {
        if (!task.icon) {
            changed = LoadIcon(task, iconSize) || changed;
        }
    }
    return changed;
}

bool TaskList::RefreshIcon(HWND window, int iconSize) {
    for (Task& task : tasks_) {
        if (task.window == window) {
            return LoadIcon(task, iconSize);
        }
    }
    return false;
}

bool TaskList::UpdateActive(HWND foreground) noexcept {
    HWND active = nullptr;
    try {
        active = ActiveTaskWindow(foreground, WindowsOf(tasks_));
    } catch (...) {
        return false;
    }
    if (active == active_) {
        return false;
    }
    active_ = active;
    return true;
}

}  // namespace seventaskbar
