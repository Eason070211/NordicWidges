#include "Autostart.h"

#include "Common.h"

namespace nw::autostart {

namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

std::wstring ExecutablePath() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = ::GetModuleFileNameW(nullptr, buffer.data(),
                                                static_cast<DWORD>(buffer.size()));
        if (len == 0) return {};
        if (len < buffer.size() - 1) {
            buffer.resize(len);
            return buffer;
        }
        buffer.resize(buffer.size() * 2);
        if (buffer.size() > 32768) return {};
    }
}

}  // namespace

std::wstring RegisteredCommand() {
    const std::wstring exe = ExecutablePath();
    if (exe.empty()) return {};
    return L"\"" + exe + L"\" --autostart";
}

bool IsEnabled() {
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD bytes = 0;
    LONG rc = ::RegQueryValueExW(key, kAutostartValueName, nullptr, &type, nullptr, &bytes);
    if (rc == ERROR_SUCCESS && type == REG_SZ && bytes > 0) {
        std::wstring value(bytes / sizeof(wchar_t), L'\0');
        rc = ::RegQueryValueExW(key, kAutostartValueName, nullptr, &type,
                                reinterpret_cast<LPBYTE>(value.data()), &bytes);
        ::RegCloseKey(key);
        if (rc == ERROR_SUCCESS) {
            while (!value.empty() && value.back() == L'\0') value.pop_back();
            return !value.empty();
        }
        return false;
    }
    ::RegCloseKey(key);
    return false;
}

bool SetEnabled(bool enabled) {
    HKEY key = nullptr;
    if (::RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                          nullptr) != ERROR_SUCCESS) {
        return false;
    }

    bool ok = false;
    if (enabled) {
        const std::wstring command = RegisteredCommand();
        if (!command.empty()) {
            const DWORD bytes = static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t));
            ok = ::RegSetValueExW(key, kAutostartValueName, 0, REG_SZ,
                                  reinterpret_cast<const BYTE*>(command.c_str()), bytes) ==
                 ERROR_SUCCESS;
        }
    } else {
        const LONG rc = ::RegDeleteValueW(key, kAutostartValueName);
        ok = (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND);
    }
    ::RegCloseKey(key);
    return ok;
}

}  // namespace nw::autostart
