#include "CandidateTheme.h"
#include <cassert>
#include <cmath>

static double Luminance(COLORREF color)
{
    auto linear = [](double value) {
        value /= 255;
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(GetRValue(color)) + 0.7152 * linear(GetGValue(color)) +
           0.0722 * linear(GetBValue(color));
}

static void CheckContrast(COLORREF a, COLORREF b)
{
    const auto ratio = (Luminance(a) + 0.05) / (Luminance(b) + 0.05);
    assert(ratio >= 4.5 || 1 / ratio >= 4.5);
}

int main()
{
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP image = CreateBitmap(32, 32, 1, 32, nullptr);
    assert(dc && image);
    HGDIOBJ old = SelectObject(dc, image);
    const RECT bounds = { 0, 0, 32, 32 };
    for (int mode = 0; mode < 8; ++mode)
    {
        const bool dark = (mode & 1) != 0, contrast = (mode & 2) != 0, reading = (mode & 4) != 0;
        const auto palette = CandidateTheme::Resolve(dark, contrast, reading);
        CandidateTheme::PaintBackground(dc, bounds, palette);
        assert(GetPixel(dc, 10, 10) == palette.background);
        assert(GetPixel(dc, 0, 0) == palette.border);
        assert(GetTextColor(dc) == palette.text);
        if (contrast)
        {
            assert(palette.background == GetSysColor(COLOR_WINDOW));
            assert(palette.text == GetSysColor(COLOR_WINDOWTEXT));
            assert(palette.selected == GetSysColor(COLOR_HIGHLIGHT));
            assert(palette.selectedText == GetSysColor(COLOR_HIGHLIGHTTEXT));
        }
        else
        {
            assert((Luminance(palette.background) < 0.1) == dark);
            CheckContrast(palette.text, palette.background);
            CheckContrast(palette.selectedText, palette.selected);
            CheckContrast(palette.secondary, palette.background);
        }
    }
    SelectObject(dc, old);
    DeleteObject(image);
    DeleteDC(dc);
}
