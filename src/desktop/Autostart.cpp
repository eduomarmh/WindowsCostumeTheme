#include "desktop/Autostart.h"

#include "core/Win.h"

#include <string>

namespace costume::autostart {
namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kValueName[] = L"WindowsCostumeTheme";

std::wstring QuotedExecutablePath() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length < path.size()) {
            path.resize(length);
            break;
        }
        path.resize(path.size() * 2);
    }
    // Without quotes a path containing spaces could be resolved to a different executable.
    return L"\"" + path + L"\"";
}

std::wstring StoredCommand() {
    wchar_t stored[1024]{};
    DWORD size = sizeof(stored);
    const auto result = RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ, nullptr, stored, &size);
    return result == ERROR_SUCCESS ? stored : L"";
}

std::wstring StartupCommand() { return QuotedExecutablePath() + L" " + kStartupArgument; }

}  // namespace

bool IsEnabled() {
    // The stored path must match, otherwise a moved executable would still be reported as registered.
    return StoredCommand().starts_with(QuotedExecutablePath());
}

void Refresh() {
    if (IsEnabled() && StoredCommand() != StartupCommand()) {
        SetEnabled(true);
    }
}

bool SetEnabled(bool enabled) {
    HKEY rawKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &rawKey, nullptr) !=
        ERROR_SUCCESS) {
        return false;
    }
    const UniqueRegKey key(rawKey);
    if (!enabled) {
        const auto result = RegDeleteValueW(key.get(), kValueName);
        return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
    }
    const auto command = StartupCommand();
    const auto bytes = static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t));
    return RegSetValueExW(key.get(), kValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()), bytes) ==
           ERROR_SUCCESS;
}

}  // namespace costume::autostart
