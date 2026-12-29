#include "shell/journal.h"

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>

#include "shell/local_files.h"
#include "win/handles.h"

namespace seventaskbar {
namespace {

constexpr ULONGLONG kMaxJournalBytes = 256 * 1024;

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
        const std::filesystem::path directory = LocalDataDirectory();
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
