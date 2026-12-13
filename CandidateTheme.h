#pragma once
#include "WindowsTheme.h"

namespace CandidateTheme
{
struct Palette
{
    COLORREF background, text, border, selected, selectedText, secondary, accent;
};

inline Palette Resolve(bool dark, bool highContrast, bool reading)
{
    if (highContrast)
    {
        return { GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT),
                 GetSysColor(COLOR_WINDOWTEXT), GetSysColor(COLOR_HIGHLIGHT),
                 GetSysColor(COLOR_HIGHLIGHTTEXT), GetSysColor(COLOR_WINDOWTEXT),
                 GetSysColor(COLOR_WINDOWTEXT) };
    }
    if (dark)
    {
        return { RGB(32, 32, 32), RGB(245, 245, 245), RGB(82, 82, 82),
                 RGB(50, 74, 96), RGB(255, 255, 255), RGB(198, 198, 198), RGB(96, 205, 255) };
    }
    return { reading ? RGB(255, 252, 245) : RGB(255, 255, 255),
             reading ? RGB(64, 54, 40) : RGB(0, 0, 0),
             reading ? RGB(198, 186, 164) : RGB(164, 164, 164),
             RGB(220, 235, 255), RGB(0, 0, 0), RGB(80, 80, 80), RGB(0, 120, 215) };
}

inline Palette Current(bool reading = false)
{
    const auto mode = WindowsTheme::Current();
    return Resolve(mode == WindowsTheme::Mode::Dark, mode == WindowsTheme::Mode::HighContrast, reading);
}

inline void PaintBackground(HDC dc, const RECT& rect, const Palette& palette)
{
    const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    const COLORREF previous = SetDCBrushColor(dc, palette.background);
    FillRect(dc, &rect, brush);
    SetDCBrushColor(dc, palette.border);
    FrameRect(dc, &rect, brush);
    SetDCBrushColor(dc, previous);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, palette.text);
}
}
