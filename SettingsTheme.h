#pragma once
#include "WindowsTheme.h"
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <string>
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")

namespace SettingsTheme
{
constexpr COLORREF surface = RGB(32, 32, 32);
constexpr COLORREF field = RGB(43, 43, 43);
constexpr COLORREF text = RGB(245, 245, 245);
constexpr COLORREF disabled = RGB(165, 165, 165);
constexpr COLORREF accent = RGB(96, 205, 255);
constexpr wchar_t darkProperty[] = L"Sumire.Settings.Dark";

inline bool IsDark(HWND window)
{
    return GetPropW(window, darkProperty) != nullptr;
}

inline HBRUSH Brush(HDC dc, COLORREF color)
{
    SetDCBrushColor(dc, color);
    return static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
}

inline void PaintControl(HWND h, HDC dc, bool combo)
{
    const int saved = SaveDC(dc);
    RECT bounds{};
    GetClientRect(h, &bounds);
    const auto type = GetWindowLongPtrW(h, GWL_STYLE) & BS_TYPEMASK;
    const bool check = !combo && type == BS_AUTOCHECKBOX;
    const bool enabled = IsWindowEnabled(h) != FALSE;
    const bool focused = GetFocus() == h;
    const bool checked = check && SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool pressed = combo ? SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0) != 0 :
        (SendMessageW(h, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
    POINT mouse{};
    GetCursorPos(&mouse);
    ScreenToClient(h, &mouse);
    const bool hot = enabled && PtInRect(&bounds, mouse);
    const auto fg = enabled ? text : disabled;
    const auto border = focused || (!combo && type == BS_DEFPUSHBUTTON) ? accent :
        hot ? RGB(150, 150, 150) : RGB(92, 92, 92);
    const auto fill = pressed ? RGB(46, 70, 85) : hot ? RGB(65, 65, 65) :
        combo ? field : RGB(52, 52, 52);
    FillRect(dc, &bounds, Brush(dc, check ? surface : fill));
    if (!check) FrameRect(dc, &bounds, Brush(dc, border));
    const int mid = bounds.bottom / 2;
    RECT caption = bounds;
    InflateRect(&caption, -6, 0);
    if (check || combo)
    {
        if (check)
        {
            RECT box{ 1, mid - 7, 15, mid + 7 };
            FillRect(dc, &box, Brush(dc, checked ? (enabled ? accent : disabled) : fill));
            FrameRect(dc, &box, Brush(dc, checked ? (enabled ? accent : disabled) : border));
            caption.left = 21;
        }
        else caption.right -= 19;
        if (checked || combo)
        {
            HPEN pen = CreatePen(PS_SOLID, 2, check ? surface : fg);
            auto previous = SelectObject(dc, pen);
            const int x = check ? 8 : bounds.right - 13;
            MoveToEx(dc, x - 4, mid - (check ? 0 : 2), nullptr);
            LineTo(dc, x - (check ? 1 : 0), mid + (check ? 3 : 2));
            LineTo(dc, x + 4, mid - (check ? 3 : 2));
            SelectObject(dc, previous);
            DeleteObject(pen);
        }
    }
    if (auto font = SendMessageW(h, WM_GETFONT, 0, 0)) SelectObject(dc, reinterpret_cast<HFONT>(font));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, fg);
    std::wstring label(GetWindowTextLengthW(h) + 1, L'\0');
    const int length = GetWindowTextW(h, label.data(), static_cast<int>(label.size()));
    DrawTextW(dc, label.data(), length, &caption, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS |
        (check || combo ? DT_LEFT : DT_CENTER) | (combo ? DT_NOPREFIX : DT_HIDEPREFIX));
    if (focused && check)
    {
        InflateRect(&caption, 0, -1);
        DrawFocusRect(dc, &caption);
    }
    RestoreDC(dc, saved);
}

inline LRESULT CALLBACK ControlProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR combo)
{
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, ControlProc, id);
    if (!IsDark(GetParent(h))) return DefSubclassProc(h, msg, wp, lp);
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT)
    {
        PAINTSTRUCT ps{};
        auto dc = msg == WM_PAINT ? BeginPaint(h, &ps) : reinterpret_cast<HDC>(wp);
        if (dc) PaintControl(h, dc, combo != 0);
        if (msg == WM_PAINT) EndPaint(h, &ps);
        return 0;
    }
    if (msg == WM_MOUSEMOVE)
    {
        TRACKMOUSEEVENT track{ sizeof(track), TME_LEAVE, h, 0 };
        TrackMouseEvent(&track);
    }
    const auto result = DefSubclassProc(h, msg, wp, lp);
    switch (msg)
    {
    case WM_ENABLE: case WM_SETFOCUS: case WM_KILLFOCUS: case WM_SETTEXT:
    case WM_MOUSEMOVE: case WM_MOUSELEAVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP:
    case WM_KEYDOWN: case WM_KEYUP: case BM_SETCHECK: case BM_SETSTATE:
    case CB_SETCURSEL: case CB_SHOWDROPDOWN: case WM_CAPTURECHANGED:
        InvalidateRect(h, nullptr, FALSE);
    }
    return result;
}

inline void Apply(HWND window, WindowsTheme::Mode mode)
{
    const BOOL dark = mode == WindowsTheme::Mode::Dark;
    if (dark) SetPropW(window, darkProperty, reinterpret_cast<HANDLE>(1));
    else RemovePropW(window, darkProperty);
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    for (auto h = GetWindow(window, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT))
    {
        wchar_t type[32]{};
        GetClassNameW(h, type, ARRAYSIZE(type));
        const bool combo = !_wcsicmp(type, WC_COMBOBOXW);
        if (combo || !_wcsicmp(type, WC_BUTTONW))
            SetWindowSubclass(h, ControlProc, 1, combo);
        if (combo || !_wcsicmp(type, WC_LISTBOXW) || !_wcsicmp(type, WC_EDITW))
            SetWindowTheme(h, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
    }
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

inline LRESULT CALLBACK ParentProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR warning)
{
    if (msg == WM_NCDESTROY)
    {
        RemovePropW(h, darkProperty);
        RemoveWindowSubclass(h, ParentProc, id);
    }
    if (msg == WM_SETTINGCHANGE || msg == WM_THEMECHANGED || msg == WM_SYSCOLORCHANGE)
    {
        const auto result = DefSubclassProc(h, msg, wp, lp);
        Apply(h, WindowsTheme::Current());
        return result;
    }
    const bool dark = IsDark(h);
    auto dc = reinterpret_cast<HDC>(wp);
    if (msg == WM_ERASEBKGND && dark)
    {
        RECT r{};
        GetClientRect(h, &r);
        FillRect(dc, &r, Brush(dc, surface));
        return 1;
    }
    if (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLOREDIT ||
        msg == WM_CTLCOLORLISTBOX || msg == WM_CTLCOLORBTN)
    {
        const bool warn = warning && warning == static_cast<DWORD_PTR>(lp);
        if (dark)
        {
            const auto child = reinterpret_cast<HWND>(lp);
            wchar_t type[32]{};
            GetClassNameW(child, type, ARRAYSIZE(type));
            const bool input = msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX ||
                !_wcsicmp(type, WC_EDITW) || !_wcsicmp(type, WC_COMBOBOXW);
            const auto bg = input ? field : surface;
            SetBkColor(dc, bg);
            SetTextColor(dc, warn ? RGB(255, 155, 155) : IsWindowEnabled(child) ? text : disabled);
            return reinterpret_cast<LRESULT>(Brush(dc, bg));
        }
        if (warn && WindowsTheme::Current() == WindowsTheme::Mode::Light)
        {
            SetTextColor(dc, RGB(180, 32, 32));
            SetBkMode(dc, TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

inline void Attach(HWND window, HWND warning = nullptr)
{
    SetWindowSubclass(window, ParentProc, 1, reinterpret_cast<DWORD_PTR>(warning));
    Apply(window, WindowsTheme::Current());
}
}
