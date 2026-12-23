#pragma once

#include "core/Win.h"

namespace costume {

class TrayIcon {
public:
    TrayIcon(HWND owner, UINT callbackMessage, HICON icon, const wchar_t* tooltip);
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    // Explorer forgets every icon when it restarts, so this is also called on TaskbarCreated.
    void Show();

private:
    HWND owner_;
    UINT message_;
    HICON icon_;
    const wchar_t* tooltip_;
};

}  // namespace costume
