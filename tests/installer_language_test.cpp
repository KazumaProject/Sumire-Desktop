#include "SumireInstaller.cpp"
#include <iostream>
#include <stdexcept>

static void Check(bool ok, const char* reason)
{
    if (!ok) throw std::runtime_error(reason);
}

static std::wstring Label(HWND control)
{
    wchar_t text[512]{};
    GetWindowTextW(control, text, ARRAYSIZE(text));
    return text;
}

static bool Shown(HWND control)
{
    return (GetWindowLongW(control, GWL_STYLE) & WS_VISIBLE) != 0;
}

static void CheckLayout(HWND window)
{
    Check(!IsWindowVisible(window), "test window must stay hidden");
    RECT client{};
    GetClientRect(window, &client);
    MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&client), 2);
    std::vector<RECT> controls;
    for (auto h = GetWindow(window, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT))
    {
        if (!Shown(h)) continue;
        RECT r{}, overlap{};
        GetWindowRect(h, &r);
        Check(IntersectRect(&overlap, &r, &client) && EqualRect(&overlap, &r), "control outside client area");
        for (const auto& other : controls)
            Check(!IntersectRect(&overlap, &r, &other), "overlapping controls");
        controls.push_back(r);
        const int id = GetDlgCtrlID(h);
        if (id == IdInstallPathEdit) continue;
        const auto label = Label(h);
        if (label.empty() && id == IdStatus) continue;
        Check(!label.empty(), "empty label");
        const bool multiline = id == IdBody || id == IdStatus;
        const int margin = id == IdTitle || id == IdInstallPathLabel || multiline ? 0 : 22;
        HDC dc = GetDC(h);
        auto previous = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0)));
        RECT size{0, 0, r.right - r.left - margin, 0};
        DrawTextW(dc, label.c_str(), -1, &size, DT_CALCRECT | DT_NOPREFIX | (multiline ? DT_WORDBREAK : DT_SINGLELINE));
        SelectObject(dc, previous);
        ReleaseDC(h, dc);
        if (size.bottom > r.bottom-r.top || size.right + margin > r.right-r.left)
        {
            std::cerr << "Control " << id << " needs " << size.right + margin << "x" << size.bottom
                      << " but has " << r.right-r.left << "x" << r.bottom-r.top << "\n";
            throw std::runtime_error("clipped text");
        }
    }
}

static void Exercise(bool offline)
{
    InstallerOptions options;
    options.allowModelDownloadDuringInstall = !offline;
    options.installDirectory = L"C:\\Sumire";
    HWND h = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kWindowClassName, L"",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, 0, 0, 530, 420,
        nullptr, nullptr, GetModuleHandleW(nullptr), &options);
    Check(h != nullptr, "create wizard");
    auto* state = GetWizardState(h);
    auto click = [h](int id) { SendMessageW(h, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), 0); };
    Check(Label(h) == L"Sumire IME セットアップ" && Label(state->nextButton) == L"次へ", "Japanese default");
    CheckLayout(h);
    click(IdLanguage);
    Check(Label(state->nextButton) == L"Next >", "English welcome");
    CheckLayout(h);
    click(IdNext);
    Check(Shown(state->downloadModelCheck) == !offline, "model visibility");
    CheckLayout(h);
    SetWindowTextW(state->installPathEdit, L"C:\\日本語のパス");
    SetChecked(state->startMenuShortcutCheck, false);
    SetChecked(state->downloadModelCheck, false);
    click(IdLanguage);
    Check(Label(state->nextButton) == L"インストール", "Japanese options");
    CheckLayout(h);
    click(IdBack);
    click(IdNext);
    Check(Label(state->installPathEdit) == L"C:\\日本語のパス" && !IsChecked(state->startMenuShortcutCheck)
        && !IsChecked(state->downloadModelCheck), "options changed");
    Check(Shown(state->downloadModelCheck) == !offline, "model visibility after language switch");
    state->page = WizardPage::Progress;
    UpdateWizardPage(h);
    Check(!Shown(GetDlgItem(h, IdLanguage)) && !IsWindowEnabled(state->nextButton), "progress buttons");
    CheckLayout(h);
    state->page = WizardPage::Finish;
    std::vector<EmbeddedPayloadEntry> entries;
    bool found = false;
    Check(!LoadEmbeddedPayloadManifest({}, &entries, &found, &state->error), "missing installer");
    UpdateWizardPage(h);
    Check(Label(state->status) == L"インストーラーを開けませんでした。", "Japanese error");
    CheckLayout(h);
    click(IdLanguage);
    Check(Label(state->status) == L"Failed to open the installer executable.", "English error");
    CheckLayout(h);
    state->installSucceeded = true;
    UpdateWizardPage(h);
    CheckLayout(h);
    click(IdLanguage);
    Check(Label(state->nextButton) == L"完了" && Shown(state->launchSettingsCheck) &&
          !Shown(state->status), "Japanese finish");
    CheckLayout(h);
    DestroyWindow(h);
}

int main()
{
    try
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kWindowClassName;
        Check(RegisterClassW(&wc) != 0, "register wizard");
        Exercise(false);
        Exercise(true);
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
