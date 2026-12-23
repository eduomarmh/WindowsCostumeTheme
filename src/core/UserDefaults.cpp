#include "core/UserDefaults.h"

#include "core/Text.h"
#include "core/Win.h"

#define SECURITY_WIN32
#include <security.h>

namespace costume {
namespace {

std::wstring AccountName() {
    wchar_t name[256]{};
    ULONG size = ARRAYSIZE(name);
    if (GetUserNameExW(NameDisplay, name, &size) && name[0]) {
        return name;
    }
    size = ARRAYSIZE(name);
    return GetUserNameW(name, &size) ? name : L"";
}

bool Uses24Hours() {
    DWORD value = 0;
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_ITIME | LOCALE_RETURN_NUMBER, reinterpret_cast<LPWSTR>(&value),
                    sizeof(value) / sizeof(wchar_t));
    return value == 1;
}

}  // namespace

Settings UserDefaults() {
    Settings settings;
    if (auto name = SanitizeName(AccountName(), kMaxNameLength); !name.empty()) {
        settings.displayName = std::move(name);
    }
    if (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_ARABIC) {
        settings.language = settings.clockLanguage = Language::Arabic;
    }
    settings.use24Hour = Uses24Hours();
    return settings;
}

}  // namespace costume
