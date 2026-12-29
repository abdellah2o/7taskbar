#include "shell/local_files.h"

#include <windows.h>

#include <shlobj.h>

#include <memory>
#include <system_error>

#include "win/handles.h"

namespace seventaskbar {
namespace {

struct CoTaskMemFreer {
    void operator()(wchar_t* memory) const noexcept { CoTaskMemFree(memory); }
};

}  // namespace

std::filesystem::path LocalDataDirectory() {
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

std::optional<std::string> ReadWholeFile(const std::filesystem::path& path,
                                         std::size_t maxBytes) {
    const HANDLE raw =
        CreateFileW(path.c_str(), GENERIC_READ,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    const UniqueHandle file(raw);
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size) || size.QuadPart < 0 ||
        static_cast<ULONGLONG>(size.QuadPart) > maxBytes) {
        return std::nullopt;
    }
    std::string content(static_cast<std::size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    if (!content.empty() && !ReadFile(file.get(), content.data(),
                                      static_cast<DWORD>(content.size()), &read, nullptr)) {
        return std::nullopt;
    }
    content.resize(read);
    return content;
}

bool ReplaceWholeFile(const std::filesystem::path& path, std::string_view content,
                      bool durable) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return false;
    }
    std::filesystem::path temporary = path;
    temporary += L".tmp";
    {
        const HANDLE raw = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr,
                                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (raw == INVALID_HANDLE_VALUE) {
            return false;
        }
        const UniqueHandle file(raw);
        DWORD written = 0;
        if (!WriteFile(file.get(), content.data(), static_cast<DWORD>(content.size()),
                       &written, nullptr) ||
            written != content.size() || (durable && !FlushFileBuffers(file.get()))) {
            return false;
        }
    }
    return MoveFileExW(temporary.c_str(), path.c_str(),
                       MOVEFILE_REPLACE_EXISTING |
                           (durable ? MOVEFILE_WRITE_THROUGH : 0u)) != FALSE;
}

}  // namespace seventaskbar
