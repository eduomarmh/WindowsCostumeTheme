#pragma once

#include "core/Win.h"

namespace costume {

// Uses the same command as "View > Show desktop icons", so the shell menu always stays in sync.
class DesktopIcons {
public:
    void Bind(HWND iconView) noexcept { iconView_ = iconView; }

    bool Visible() const noexcept;
    void SetVisible(bool visible) const noexcept;

private:
    HWND iconView_ = nullptr;
};

}  // namespace costume
