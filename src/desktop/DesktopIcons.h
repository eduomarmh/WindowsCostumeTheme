#pragma once

#include "core/Win.h"

namespace costume {

// Uses the same command as "View > Show desktop icons", so the shell menu always stays in sync.
class DesktopIcons {
public:
    void Bind(HWND iconView) noexcept { iconView_ = iconView; }

    bool Visible() const noexcept;

    // Returns at once. The shell needs a moment to redraw a full desktop, and the animation must not wait for it.
    void SetVisible(bool visible) noexcept;

private:
    HWND iconView_ = nullptr;
    bool requested_ = true;
    ULONGLONG requestedUntil_ = 0;
};

}  // namespace costume
