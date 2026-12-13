#include "SumireSettingsApp.cpp"
#include <iostream>

static std::wstring language;

SumireSettingsStore::Settings SumireSettingsStore::Load()
{
    Settings settings;
    settings.settingsUiLanguage = language;
    settings.jisKanaInput = language == L"ja";
    return settings;
}

bool SumireSettingsStore::Save(const Settings&) { return false; }
std::wstring SumireSettingsStore::GetInstallRegistryPath() { return L"Software\\SumireLayoutTest"; }

static bool CheckLayout(HWND window)
{
    RECT client{};
    GetClientRect(window, &client);
    MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&client), 2);
    bool pass = !IsWindowVisible(window);
    std::vector<RECT> controls;
    for (auto h = GetWindow(window, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT))
    {
        const LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE);
        if (!(style & WS_VISIBLE)) continue;
        const int id = GetDlgCtrlID(h);
        RECT r{}, intersection{};
        GetWindowRect(h, &r);
        if (!IntersectRect(&intersection, &r, &client) || !EqualRect(&intersection, &r))
        {
            std::cerr << "Outside client area at " << id << "\n";
            pass = false;
        }
        for (const auto& other : controls)
        {
            if (IntersectRect(&intersection, &r, &other))
            {
                std::cerr << "Overlap at " << id << "\n";
                pass = false;
            }
        }
        controls.push_back(r);
        wchar_t type[64]{};
        GetClassNameW(h, type, ARRAYSIZE(type));
        const bool button = _wcsicmp(type, L"BUTTON") == 0;
        if (!button && _wcsicmp(type, L"STATIC")) continue;
        const auto label = GetWindowTextString(h);
        if (label.empty()) continue;
        const int margin = !button ? 0 : (style & BS_TYPEMASK) == BS_AUTOCHECKBOX ? 24 : 18;
        const LONG width = r.right - r.left;
        const LONG height = r.bottom - r.top;
        HDC dc = GetDC(h);
        const auto font = reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0));
        const auto old = font ? SelectObject(dc, font) : nullptr;
        RECT needed{0, 0, width - margin, 0};
        DrawTextW(dc, label.c_str(), -1, &needed, DT_CALCRECT | DT_NOPREFIX |
                  (button ? DT_SINGLELINE : DT_WORDBREAK));
        if (old) SelectObject(dc, old);
        ReleaseDC(h, dc);
        if (id == IdButtonUninstall || id == IdCheckZenzServiceEnabled)
            std::cout << "Control " << id << " needs " << needed.right + margin << " px, available " << width << "\n";
        if (needed.right + margin > width || needed.bottom > height)
        {
            std::cerr << "Clipped at " << id << " y=" << r.top - client.top << " needs "
                      << needed.right + margin << "x" << needed.bottom << " has " << width << "x" << height << "\n";
            pass = false;
        }
    }
    return pass;
}

static bool CheckTheme(HWND window)
{
    auto state = GetWindowState(window);
    const bool checked = GetCheckBoxState(GetDlgItem(window, IdCheckJisKana));
    SettingsTheme::Apply(window, WindowsTheme::Mode::Dark);
    HDC dc = CreateCompatibleDC(nullptr);
    auto bitmap = CreateBitmap(700, 740, 1, 32, nullptr);
    auto old = SelectObject(dc, bitmap);
    SendMessageW(window, WM_ERASEBKGND, reinterpret_cast<WPARAM>(dc), 0);
    bool pass = GetPixel(dc, 1, 1) == SettingsTheme::surface;
    for (auto child : { state->dictionaryList, state->candidatePageSize, state->zenzWarning })
    {
        const auto msg = child == state->dictionaryList ? WM_CTLCOLORLISTBOX :
            child == state->candidatePageSize ? WM_CTLCOLOREDIT : WM_CTLCOLORSTATIC;
        SendMessageW(window, msg, reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(child));
        pass &= GetBkColor(dc) == (child == state->zenzWarning ? SettingsTheme::surface : SettingsTheme::field);
        pass &= GetTextColor(dc) != GetBkColor(dc);
    }
    for (auto child : { GetDlgItem(window, IdButtonUninstall), state->zenzServiceEnabled, state->settingsLanguage })
    {
        PatBlt(dc, 0, 0, 700, 740, WHITENESS);
        SendMessageW(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
        pass &= GetRValue(GetPixel(dc, 3, 2)) < 100;
    }
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    SettingsTheme::Apply(window, WindowsTheme::Mode::Light);
    pass &= !SettingsTheme::IsDark(window);
    SettingsTheme::Apply(window, WindowsTheme::Mode::HighContrast);
    pass &= !SettingsTheme::IsDark(window);
    SendMessageW(window, WM_THEMECHANGED, 0, 0);
    pass &= SettingsTheme::IsDark(window) == (WindowsTheme::Current() == WindowsTheme::Mode::Dark);
    return pass && checked == GetCheckBoxState(GetDlgItem(window, IdCheckJisKana));
}

int main()
{
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    WNDCLASSW wc{};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kWindowClassName;
    if (!RegisterClassW(&wc)) return 1;
    bool pass = true;
    for (const auto lang : {L"ja", L"en"})
    {
        language = lang;
        HWND h = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kWindowClassName, L"",
            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, 0, 0, 652, 724,
            nullptr, nullptr, wc.hInstance, nullptr);
        if (!h || !GetDlgItem(h, IdButtonUninstall) || !GetDlgItem(h, IdCheckZenzServiceEnabled)) return 2;
        if (!GetDlgItem(h, IdCheckJisKana) ||
            GetCheckBoxState(GetDlgItem(h, IdCheckJisKana)) != (language == L"ja")) return 3;
        pass &= CheckLayout(h);
        pass &= CheckTheme(h);
        if (!GetDlgItem(h, IdTemplates)) return 4;
        struct alignas(DWORD) TestDialog { DLGTEMPLATE header; WORD menu, cls, title; } dialog{};
        dialog.header.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
        TemplateEditor::State editor{h, {}, language, GetWindowState(h)->uiFont};
        editor.store.rows.push_back({L"れい", L"例文\n二行目"});
        HWND d = CreateDialogIndirectParamW(wc.hInstance, &dialog.header, h, TemplateEditor::Proc,
            reinterpret_cast<LPARAM>(&editor));
        if (!d || !CheckLayout(d)) return 5;
        SendDlgItemMessageW(d, TemplateEditor::List, LB_SETCURSEL, 0, 0);
        SendMessageW(d, WM_COMMAND, MAKEWPARAM(TemplateEditor::List, LBN_SELCHANGE), 0);
        if (GetWindowTextString(GetDlgItem(d, TemplateEditor::Body)) != L"例文\r\n二行目") return 6;
        DestroyWindow(d);
        if(!GetDlgItem(h,IdHistory))return 7;
        HistoryEditor::State history{h,language,GetWindowState(h)->uiFont};
        HWND historyWindow=CreateDialogIndirectParamW(wc.hInstance,&dialog.header,h,HistoryEditor::Proc,
            reinterpret_cast<LPARAM>(&history));
        if(!historyWindow)return 8;
        for(auto kind:{AndroidUserDictionary::Collection::Symbols, AndroidUserDictionary::Collection::Clipboard,
                       AndroidUserDictionary::Collection::Prompts}){
            history.store.kind=kind;
            HistoryEditor::ShowRows(historyWindow,history);
            pass &= CheckLayout(historyWindow);
        }
        DestroyWindow(historyWindow);
        DestroyWindow(h);
    }
    return pass ? 0 : 3;
}
