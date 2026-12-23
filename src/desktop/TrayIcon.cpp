#include "desktop/TrayIcon.h"

#include <shellapi.h>

namespace costume {
namespace {

constexpr UINT kIconId = 1;

NOTIFYICONDATAW MakeData(HWND owner) {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = owner;
    data.uID = kIconId;
    return data;
}

}  // namespace

TrayIcon::TrayIcon(HWND owner, UINT callbackMessage, HICON icon, const wchar_t* tooltip)
    : owner_(owner), message_(callbackMessage), icon_(icon), tooltip_(tooltip) {
    Show();
}

TrayIcon::~TrayIcon() {
    auto data = MakeData(owner_);
    Shell_NotifyIconW(NIM_DELETE, &data);
}

void TrayIcon::Show() {
    auto data = MakeData(owner_);
    data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = message_;
    data.hIcon = icon_;
    lstrcpynW(data.szTip, tooltip_, ARRAYSIZE(data.szTip));
    Shell_NotifyIconW(NIM_ADD, &data);

    data.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &data);
}

}  // namespace costume
