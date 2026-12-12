/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Report video modes for the monitor containing the DE game window
 ****************************************************************************/
#pragma once
#include <game/CGameSettingsProfile.h>
#ifdef _WIN32
    #include <windows.h>
    #include <algorithm>
    #include <vector>

namespace mta::game_de
{
    class CGameDisplaySettingsDE : public MtaGame::CGameSettingsProfile
    {
    public:
        unsigned int GetNumVideoModes() override
        {
            RefreshDisplay();
            return static_cast<unsigned int>(modes.size());
        }

        VideoMode* GetVideoModeInfo(VideoMode* output, unsigned int index) override
        {
            if (!output)
                return nullptr;
            MONITORINFOEXW monitor{};
            const auto     handle = GetWindowMonitor(monitor);
            if (!handle)
                return nullptr;
            if (index == 0)
            {
                VideoMode desktop{};
                if (!ReadMode(monitor.szDevice, ENUM_CURRENT_SETTINGS, desktop) || !desktop.width)
                    return nullptr;
                *output = desktop;
                return output;
            }
            if (modes.empty() || handle != selectedMonitor)
                RefreshDisplay();
            if (index >= modes.size())
                return nullptr;
            *output = modes[index];
            return output;
        }

        bool IsUnsafeResolution(int width, int height) override
        {
            VideoMode desktop{};
            // The caller can already own a guarded settings operation.
            // Read this display directly to avoid reentering its SDK wrapper.
            if (!CGameDisplaySettingsDE::GetVideoModeInfo(&desktop, 0))
                return width > 800 || height > 600;
            return width > desktop.width || height > desktop.height;
        }

    protected:
        // The session keeps its selected game window alive for the settings lifetime.
        explicit CGameDisplaySettingsDE(HWND window = nullptr) noexcept : window(window) {}

    private:
        HMONITOR GetWindowMonitor(MONITORINFOEXW& monitor) const noexcept
        {
            DWORD process = 0;
            if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId())
                return nullptr;
            const auto handle = MonitorFromWindow(window, MONITOR_DEFAULTTONULL);
            monitor.cbSize = sizeof(MONITORINFOEXW);
            return handle && GetMonitorInfoW(handle, &monitor) ? handle : nullptr;
        }

        static bool ReadMode(const wchar_t* device, DWORD index, VideoMode& output) noexcept
        {
            DEVMODEW mode{};
            mode.dmSize = sizeof(mode);
            if (!EnumDisplaySettingsW(device, index, &mode))
                return false;
            // DE's desktop renderer uses true colour. 32-bit Windows RGB
            // display modes have the SDK's RwRasterFormat888 pixel format.
            constexpr int rgb888 = 0x0600;
            if (mode.dmBitsPerPel == 32 && mode.dmPelsWidth && mode.dmPelsHeight)
            {
                const int flags =
                    (index == ENUM_CURRENT_SETTINGS ? 0 : rwVIDEOMODEEXCLUSIVE) | ((mode.dmDisplayFlags & DM_INTERLACED) ? rwVIDEOMODEINTERLACE : 0);
                output = {static_cast<int>(mode.dmPelsWidth), static_cast<int>(mode.dmPelsHeight),       32,
                          static_cast<VideoModeFlag>(flags),  static_cast<int>(mode.dmDisplayFrequency), rgb888};
            }
            return true;
        }

        void RefreshDisplay()
        {
            MONITORINFOEXW         monitor{};
            const auto             handle = GetWindowMonitor(monitor);
            VideoMode              desktop{};
            std::vector<VideoMode> current;
            if (handle && ReadMode(monitor.szDevice, ENUM_CURRENT_SETTINGS, desktop) && desktop.width)
            {
                current.push_back(desktop);
                for (DWORD i = 0;; ++i)
                {
                    VideoMode mode{};
                    if (!ReadMode(monitor.szDevice, i, mode))
                        break;
                    if (!mode.width)
                        continue;
                    // RenderWare exposes a resolution/format once, at its
                    // highest refresh rate. Row zero is always the desktop.
                    const auto found = std::find_if(current.begin() + 1, current.end(), [&](const VideoMode& item)
                                                    { return item.width == mode.width && item.height == mode.height && item.flags == mode.flags; });
                    if (found == current.end())
                        current.push_back(mode);
                    else if (mode.refRate > found->refRate)
                        *found = mode;
                }
            }
            modes.swap(current);
            selectedMonitor = handle;
        }

        HWND                   window;
        HMONITOR               selectedMonitor = nullptr;
        std::vector<VideoMode> modes;
    };
}
#else
namespace mta::game_de
{
    using CGameDisplaySettingsDE = MtaGame::CGameSettingsProfile;
}
#endif
