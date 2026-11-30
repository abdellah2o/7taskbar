#pragma once

#include <windows.h>

#include <memory>
#include <type_traits>

namespace seventaskbar {

struct HandleCloser {
    void operator()(HANDLE handle) const noexcept {
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
        }
    }
};
using UniqueHandle = std::unique_ptr<std::remove_pointer_t<HANDLE>, HandleCloser>;

// Verrou sur un mutex nommé, relâché à la destruction.
class MutexLock {
public:
    MutexLock(const wchar_t* name, DWORD timeoutMs) noexcept
        : mutex_(CreateMutexW(nullptr, FALSE, name)) {
        if (mutex_) {
            const DWORD result = WaitForSingleObject(mutex_.get(), timeoutMs);
            owned_ = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
        }
    }
    ~MutexLock() {
        if (owned_) {
            ReleaseMutex(mutex_.get());
        }
    }
    MutexLock(const MutexLock&) = delete;
    MutexLock& operator=(const MutexLock&) = delete;

    bool owned() const noexcept { return owned_; }

private:
    UniqueHandle mutex_;
    bool owned_ = false;
};

}  // namespace seventaskbar
