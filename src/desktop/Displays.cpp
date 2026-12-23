#include "desktop/Displays.h"

#include <algorithm>

namespace costume {
namespace {

BOOL CALLBACK Collect(HMONITOR monitor, HDC, LPRECT, LPARAM param) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) {
        return TRUE;
    }
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode);

    auto& displays = *reinterpret_cast<std::vector<DisplayInfo>*>(param);
    displays.push_back({monitor, info.rcMonitor, info.rcMonitor.bottom - info.rcWork.bottom, static_cast<int>(mode.dmDisplayFrequency),
                        (info.dwFlags & MONITORINFOF_PRIMARY) != 0});
    return TRUE;
}

}  // namespace

std::vector<DisplayInfo> EnumerateDisplays() {
    std::vector<DisplayInfo> displays;
    EnumDisplayMonitors(nullptr, nullptr, Collect, reinterpret_cast<LPARAM>(&displays));
    std::stable_partition(displays.begin(), displays.end(), [](const DisplayInfo& d) { return d.primary; });
    return displays;
}

}  // namespace costume
