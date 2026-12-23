#pragma once

namespace costume::autostart {

// Passed by Windows when it starts the program at sign-in.
inline constexpr wchar_t kStartupArgument[] = L"--startup";

bool IsEnabled();
bool SetEnabled(bool enabled);

// Brings the entry written by an older version up to date.
void Refresh();

}  // namespace costume::autostart
