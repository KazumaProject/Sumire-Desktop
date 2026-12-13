#pragma once
#include <windows.h>

namespace WindowsTheme
{
enum class Mode { Light, Dark, HighContrast };

inline Mode Current()
{
    HIGHCONTRASTW contrast = { sizeof(contrast) };
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON))
        return Mode::HighContrast;

    DWORD light = 1, size = sizeof(light);
    const bool dark = RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size) == ERROR_SUCCESS && !light;
    return dark ? Mode::Dark : Mode::Light;
}
}
