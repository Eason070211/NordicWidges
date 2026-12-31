#include "Log.h"

#include "Common.h"
#include "Config.h"
#include "Utf.h"

namespace nw {

void Log(std::wstring_view message) {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t prefix[64];
    std::swprintf(prefix, 64, L"[%04u-%02u-%02u %02u:%02u:%02u] ", st.wYear, st.wMonth, st.wDay,
                  st.wHour, st.wMinute, st.wSecond);
    std::wstring line = prefix;
    line.append(message);
    line += L"\r\n";

    ::OutputDebugStringW(line.c_str());

    EnsureConfigDirectory();
    const std::wstring path = LogFilePath();
    if (path.empty()) return;

    HANDLE file = ::CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;

    // Rotate when the log grows beyond ~256 KB so it never becomes a disk-space issue.
    LARGE_INTEGER size{};
    if (::GetFileSizeEx(file, &size) && size.QuadPart > (256 << 10)) {
        ::CloseHandle(file);
        ::DeleteFileW(path.c_str());
        file = ::CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
    }

    const std::string utf8 = utf::ToUtf8(line);
    DWORD written = 0;
    ::WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    ::CloseHandle(file);
}

}  // namespace nw
