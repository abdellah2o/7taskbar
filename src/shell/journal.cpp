#include "shell/journal.h"

#include <windows.h>

#include <shlobj.h>

#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>

#include "win/handles.h"

namespace seventaskbar {
namespace {

constexpr ULONGLONG kMaxJournalBytes = 256 * 1024;

struct CoTaskMemFreer {
    void operator()(wchar_t* memory) const noexcept { CoTaskMemFree(memory); }
};

std::filesystem::path JournalDirectory() {
    wchar_t custom[1024];
    const DWORD length = GetEnvironmentVariableW(
        L"SEVENTASKBAR_CONFIG_DIR", custom, static_cast<DWORD>(std::size(custom)));
    if (length > 0 && length < std::size(custom)) {
        return std::filesystem::path(custom);
    }
    PWSTR raw = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw);
    const std::unique_ptr<wchar_t, CoTaskMemFreer> folder(raw);
    return SUCCEEDED(hr) ? std::filesystem::path(folder.get()) / L"7taskbar"
                         : std::filesystem::path();
}

std::string ToUtf8(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                         static_cast<int>(text.size()), nullptr, 0,
                                         nullptr, nullptr);
    std::string result(static_cast<std::size_t>(size > 0 ? size : 0), '\0');
    if (size > 0) {
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                            result.data(), size, nullptr, nullptr);
    }
    return result;
}

}  // namespace

void WriteJournal(std::wstring_view message) noexcept {
    try {
        const std::filesystem::path directory = JournalDirectory();
        if (directory.empty()) {
            return;
        }
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        const std::filesystem::path path = directory / L"journal.txt";
        const auto size = std::filesystem::file_size(path, error);
        if (!error && size > kMaxJournalBytes) {
            MoveFileExW(path.c_str(), (directory / L"journal.ancien.txt").c_str(),
                        MOVEFILE_REPLACE_EXISTING);
        }

        SYSTEMTIME now{};
        GetLocalTime(&now);
        char stamp[32];
        std::snprintf(stamp, sizeof(stamp), "%04u-%02u-%02u %02u:%02u:%02u.%03u  ",
                      now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
                      now.wSecond, now.wMilliseconds);
        const std::string line = stamp + ToUtf8(message) + "\r\n";

        const UniqueHandle file(CreateFileW(path.c_str(), FILE_APPEND_DATA,
                                            FILE_SHARE_READ | FILE_SHARE_WRITE |
                                                FILE_SHARE_DELETE,
                                            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                            nullptr));
        if (!file || file.get() == INVALID_HANDLE_VALUE) {
            return;
        }
        DWORD written = 0;
        WriteFile(file.get(), line.data(), static_cast<DWORD>(line.size()), &written,
                  nullptr);
    } catch (...) {
    }
}

}  // namespace seventaskbar
