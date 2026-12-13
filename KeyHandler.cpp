//////////////////////////////////////////////////////////////////////
//
//  THIS CODE AND INFORMATION IS PROVIDED "AS IS" WITHOUT WARRANTY OF
//  ANY KIND, EITHER EXPRESSED OR IMPLIED, INCLUDING BUT NOT LIMITED
//  TO THE IMPLIED WARRANTIES OF MERCHANTABILITY AND/OR FITNESS FOR A
//  PARTICULAR PURPOSE.
//
//  Copyright (C) 2003  Microsoft Corporation.  All rights reserved.
//
//  KeyHandler.cpp
//
//          the handler routines for key events
//
//////////////////////////////////////////////////////////////////////

#include "Globals.h"
#include "EditSession.h"
#include "TextService.h"
#include "CandidateList.h"

#include <cwctype>

//+---------------------------------------------------------------------------
//
// CKeyHandlerEditSession
//
//----------------------------------------------------------------------------

class CKeyHandlerEditSession : public CEditSessionBase
{
public:
    CKeyHandlerEditSession(CTextService* pTextService, ITfContext* pContext, WPARAM wParam, LPARAM lParam) : CEditSessionBase(pTextService, pContext)
    {
        _wParam = wParam;
        _lParam = lParam;
    }

    // ITfEditSession
    STDMETHODIMP DoEditSession(TfEditCookie ec);

private:
    WPARAM _wParam;
    LPARAM _lParam;
};

//+---------------------------------------------------------------------------
//
// DoEditSession
//
//----------------------------------------------------------------------------

STDAPI CKeyHandlerEditSession::DoEditSession(TfEditCookie ec)
{
    if (_wParam == 'G' && (GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000))
        return _pTextService->_HandleEnglishGrammar(ec,_pContext);
    if (_wParam == VK_SPACE && (GetKeyState(VK_CONTROL) & 0x8000) &&
        (GetKeyState(VK_SHIFT) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000))
        return _pTextService->_HandleZeroQuery(ec, _pContext);
    std::wstring command;
    if (_pTextService->_TryGetKeymapCommand(_wParam, _lParam, &command))
    {
        return _pTextService->_HandleKeymapCommand(ec, _pContext, command, _wParam, _lParam);
    }

    switch (_wParam)
    {
    case VK_LEFT:
    case VK_RIGHT:
        return _pTextService->_HandleArrowKey(ec, _pContext, _wParam);

    case VK_RETURN:
        return _pTextService->_HandleReturnKey(ec, _pContext);

    case VK_SHIFT:
        return _pTextService->_HandleShiftKey(ec, _pContext);

    case VK_SPACE:
        return _pTextService->_HandleSpaceKey(ec, _pContext);

    case VK_BACK:
        return _pTextService->_HandleBackspaceKey(ec, _pContext);

    case VK_DELETE:
        return _pTextService->_HandleDeleteKey(ec, _pContext);

    case VK_ESCAPE:
        return _pTextService->_HandleEscapeKey(ec, _pContext);

    case VK_F12:
        DebugLog(L"[KeyHandler] F12 path entered\r\n");
        return _pTextService->_HandleModeToggleKey(ec, _pContext);

    default:
        if ((_wParam >= 'A' && _wParam <= 'Z') ||
            (_wParam >= '0' && _wParam <= '9'))
            return _pTextService->_HandleCharacterKey(ec, _pContext, _wParam, _lParam);
        return _pTextService->_HandleCharacterKey(ec, _pContext, _wParam, _lParam);
        break;
    }

    return S_OK;

}

static WCHAR NormalizeRawInputChar(WCHAR ch, InputMode mode)
{
    switch (mode)
    {
    case InputMode::Hiragana:
    case InputMode::HalfwidthKatakana:
    case InputMode::FullwidthKatakana:
        if (ch >= L'A' && ch <= L'Z')
        {
            return static_cast<WCHAR>(ch - L'A' + L'a');
        }
        return ch;
    case InputMode::DirectInput:
    case InputMode::FullwidthAlphanumeric:
    default:
        return ch;
    }
}

static bool TryTranslateVirtualKeyToChar(WPARAM wParam, LPARAM lParam, WCHAR* ch)
{
    if (ch == nullptr)
    {
        return false;
    }

    if ((wParam >= 'A' && wParam <= 'Z') || (wParam >= '0' && wParam <= '9'))
    {
        *ch = static_cast<WCHAR>(wParam);
        return true;
    }

    BYTE keyboardState[256] = {};
    if (!GetKeyboardState(keyboardState))
    {
        return false;
    }

    WCHAR translated[4] = {};
    const UINT scanCode = (static_cast<UINT>(lParam) >> 16) & 0xFF;
    const HKL keyboardLayout = GetKeyboardLayout(0);
    const int translatedCount = ToUnicodeEx(
        static_cast<UINT>(wParam),
        scanCode,
        keyboardState,
        translated,
        ARRAYSIZE(translated),
        0,
        keyboardLayout);

    if (translatedCount > 0 && iswprint(translated[0]))
    {
        *ch = translated[0];
        return true;
    }

    if (translatedCount < 0)
    {
        BYTE emptyState[256] = {};
        ToUnicodeEx(
            static_cast<UINT>(wParam),
            scanCode,
            emptyState,
            translated,
            ARRAYSIZE(translated),
            0,
            keyboardLayout);
    }

    return false;
}

static bool IsShiftKeyDown()
{
    return (GetKeyState(VK_SHIFT) & 0x8000) != 0;
}


//+---------------------------------------------------------------------------
//
// IsRangeCovered
//
// Returns TRUE if pRangeTest is entirely contained within pRangeCover.
//
//----------------------------------------------------------------------------

BOOL IsRangeCovered(TfEditCookie ec, ITfRange* pRangeTest, ITfRange* pRangeCover)
{
    LONG lResult;

    if (pRangeCover->CompareStart(ec, pRangeTest, TF_ANCHOR_START, &lResult) != S_OK ||
        lResult > 0)
    {
        return FALSE;
    }

    if (pRangeCover->CompareEnd(ec, pRangeTest, TF_ANCHOR_END, &lResult) != S_OK ||
        lResult < 0)
    {
        return FALSE;
    }

    return TRUE;
}

//+---------------------------------------------------------------------------
//
// _HandleCharacterKey
//
// If the keystroke happens within a composition, eat the key and return S_OK.
//
//----------------------------------------------------------------------------

HRESULT CTextService::_HandleCharacterKey(TfEditCookie ec, ITfContext* pContext, WPARAM wParam, LPARAM lParam)
{
    _explicitKana = false;
    if (_compositionState.IsZeroQueryActive()) { _CancelConversion(ec,pContext); _CloseCandidateList(); }
    if (!_IsComposing())
    {
        _StartComposition(pContext);
    }

    if (!_IsComposing())
    {
        return E_FAIL;
    }

    InputMode mode = _GetCompositionInputMode();
    WCHAR rawChar = _JisKanaCharacter(wParam, lParam);
    if (!rawChar && !TryTranslateVirtualKeyToChar(wParam, lParam, &rawChar))
    {
        _pendingAlphabeticShift = FALSE;
        return S_FALSE;
    }

    const bool alphabeticChar = (rawChar >= L'A' && rawChar <= L'Z') || (rawChar >= L'a' && rawChar <= L'z');
    if (_pendingAlphabeticShift &&
        GetEffectiveInputMode() == InputMode::Hiragana &&
        alphabeticChar)
    {
        _compositionState.SetAlphabeticPreeditActive(true);
        mode = InputMode::DirectInput;
    }
    else if (_pendingAlphabeticShift)
    {
        _pendingAlphabeticShift = FALSE;
    }

    WCHAR ch = NormalizeRawInputChar(rawChar, mode);
    if (_compositionState.IsAlphabeticPreeditActive())
    {
        if (alphabeticChar)
        {
            ch = _compositionState.GetRawInput().empty()
                ? static_cast<WCHAR>(towupper(rawChar))
                : static_cast<WCHAR>(towlower(rawChar));
        }
        else
        {
            ch = rawChar;
        }
    }

    _compositionState.Begin();
    _compositionState.InsertRawChar(ch, mode, _romajiConverter);
    _pendingAlphabeticShift = FALSE;
    _compositionPhase = _compositionState.GetPhase();
    return _UpdateCompositionText(ec, pContext);
}

HRESULT CTextService::_HandleShiftKey(TfEditCookie ec, ITfContext* pContext)
{
    UNREFERENCED_PARAMETER(ec);
    UNREFERENCED_PARAMETER(pContext);

    if (GetEffectiveInputMode() == InputMode::Hiragana &&
        _compositionState.GetPhase() != CompositionPhase::Converting &&
        _compositionState.GetPhase() != CompositionPhase::CandidateSelecting &&
        _compositionState.GetPhase() != CompositionPhase::RechunkSelecting)
    {
        _pendingAlphabeticShift = TRUE;
        return S_OK;
    }

    return S_FALSE;
}

HRESULT CTextService::_HandleShiftArrowKey(TfEditCookie ec, ITfContext* pContext, WPARAM wParam)
{
    _pendingAlphabeticShift = FALSE;
    if (!_IsComposing() || _pComposition == NULL)
    {
        return S_FALSE;
    }

    const bool adjustLeft = (wParam == VK_LEFT);
    const CompositionPhase phase = _compositionState.GetPhase();
    if (phase == CompositionPhase::RechunkSelecting)
    {
        bool moved = adjustLeft
            ? _compositionState.MoveFocusLeft()
            : _compositionState.MoveFocusRight();
        _compositionPhase = _compositionState.GetPhase();
        if (!moved)
        {
            return S_OK;
        }

        return _UpdateCompositionText(ec, pContext);
    }

    bool needsRefresh = false;
    bool shouldShowCandidateList = false;
    if (phase == CompositionPhase::Converting)
    {
        if (!_compositionState.BeginSegmentSelection())
        {
            return S_OK;
        }

        needsRefresh = true;
        shouldShowCandidateList = true;
    }
    else if (phase != CompositionPhase::CandidateSelecting)
    {
        return S_FALSE;
    }

    if (_compositionState.AdjustFocusedSegmentBoundary(adjustLeft, _romajiConverter))
    {
        needsRefresh = true;
    }

    if (!needsRefresh)
    {
        return S_OK;
    }

    _compositionPhase = _compositionState.GetPhase();
    HRESULT hr = _UpdateCompositionText(ec, pContext);
    if (FAILED(hr))
    {
        return hr;
    }

    if (shouldShowCandidateList)
    {
        return _ShowCandidateList(ec, pContext);
    }

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandleReturnKey
//
//----------------------------------------------------------------------------

HRESULT CTextService::_HandleReturnKey(TfEditCookie ec, ITfContext* pContext)
{
    _pendingAlphabeticShift = FALSE;
    CompositionPhase phase = _compositionState.GetPhase();
    if (phase == CompositionPhase::Idle)
    {
        return S_OK;
    }

    if (phase == CompositionPhase::CandidateSelecting ||
        phase == CompositionPhase::Converting ||
        phase == CompositionPhase::RechunkSelecting)
    {
        return _CommitCurrentCandidate(ec, pContext);
    }

    _TerminateComposition(ec, pContext);
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandleSpaceKey
//
//----------------------------------------------------------------------------

HRESULT CTextService::_HandleZeroQuery(TfEditCookie ec, ITfContext* pContext)
{
    _pendingAlphabeticShift = FALSE;
    if (!_IsKeyboardOpen() || HasInputScopeOverride() || GetEffectiveInputMode() != InputMode::Hiragana ||
        _compositionState.GetPhase() != CompositionPhase::Idle || _IsComposing()) return S_FALSE;
    TF_SELECTION selection{}; ULONG fetched = 0;
    if (pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched) != S_OK || !fetched || !selection.range) return S_FALSE;
    BOOL empty = FALSE;
    std::wstring context;
    if (selection.range->IsEmpty(ec, &empty) == S_OK && empty) context = _GetLeftContextText(ec,selection.range);
    selection.range->Release();
    if (!_EnsureConverter()) return S_FALSE;
    auto candidates = _kanaKanjiConverter->ZeroQueryCandidates(context);
    if (candidates.empty()) return S_OK;
    _StartComposition(pContext);
    if (!_IsComposing()) return E_FAIL;
    if (!_compositionState.BeginZeroQuery(candidates)) { _TerminateComposition(ec,pContext); return S_FALSE; }
    _compositionPhase = _compositionState.GetPhase();
    auto hr = _UpdateCompositionText(ec,pContext);
    if (SUCCEEDED(hr)) hr = _ShowCandidateList(ec,pContext);
    if (FAILED(hr)) { _CancelConversion(ec,pContext); _CloseCandidateList(); }
    return hr;
}

HRESULT CTextService::_HandleSpaceKey(TfEditCookie ec, ITfContext* pContext)
{
    _explicitKana = false;
    if (_compositionState.IsZeroQueryActive()) return _SelectNextCandidate(ec,pContext);
    _pendingAlphabeticShift = FALSE;
    const bool shiftDown = IsShiftKeyDown();
    CompositionPhase phase = _compositionState.GetPhase();
    if (phase == CompositionPhase::Idle)
    {
        return S_OK;
    }

    if (phase == CompositionPhase::CandidateSelecting)
    {
        if (!shiftDown)
        {
            return _SelectNextCandidate(ec, pContext);
        }

        if (!_compositionState.BeginRechunkSelection(_romajiConverter))
        {
            return S_OK;
        }

        _compositionPhase = _compositionState.GetPhase();
        HRESULT hr = _UpdateCompositionText(ec, pContext);
        if (FAILED(hr))
        {
            return hr;
        }

        return _ShowCandidateList(ec, pContext);
    }

    if (phase == CompositionPhase::RechunkSelecting)
    {
        return _SelectNextCandidate(ec, pContext);
    }

    if (phase == CompositionPhase::Converting)
    {
        if (!_compositionState.BeginSegmentSelection())
        {
            return S_OK;
        }

        if (shiftDown)
        {
            _compositionState.BeginRechunkSelection(_romajiConverter);
        }

        _compositionPhase = _compositionState.GetPhase();
        HRESULT hr = _UpdateCompositionText(ec, pContext);
        if (FAILED(hr))
        {
            return hr;
        }

        return _ShowCandidateList(ec, pContext);
    }

    std::wstring leftContext,rightContext;
    if (_pComposition != NULL)
    {
        ITfRange* pRangeComposition = NULL;
        if (_pComposition->GetRange(&pRangeComposition) == S_OK && pRangeComposition != NULL)
        {
            leftContext = _GetLeftContextText(ec, pRangeComposition);
            rightContext = _GetRightContextText(ec,pRangeComposition);
            pRangeComposition->Release();
        }
    }

    std::vector<ConversionCandidate> liveZenzCandidates;
    {
        std::lock_guard<std::mutex> lock(_liveConversionMutex);
        if (_liveConversionEnabled != FALSE &&
            _liveZenzCandidateHasFinal &&
            _liveZenzCandidateReading == _compositionState.GetReading() &&
            _liveZenzCandidateLeftContext == leftContext && _liveZenzCandidateRightContext == rightContext &&
            !_liveZenzCandidateSurface.empty())
        {
            ConversionCandidate candidate;
            candidate.reading = _liveZenzCandidateReading;
            candidate.surface = _liveZenzCandidateSurface;

            BunsetsuConversion bunsetsu;
            bunsetsu.start = 0;
            bunsetsu.length = static_cast<int>(_liveZenzCandidateReading.size());
            bunsetsu.reading = _liveZenzCandidateReading;
            bunsetsu.surface = _liveZenzCandidateSurface;
            bunsetsu.alternatives.push_back(_liveZenzCandidateSurface);
            if (_liveZenzCandidateSurface != _liveZenzCandidateReading)
            {
                bunsetsu.alternatives.push_back(_liveZenzCandidateReading);
            }
            candidate.bunsetsu.push_back(std::move(bunsetsu));
            liveZenzCandidates.push_back(std::move(candidate));
        }
    }

    if (!_EnsureConverter()) return S_FALSE;
    if (!_compositionState.StartConversion(
            *_kanaKanjiConverter,
            _GetCompositionInputMode(),
            _romajiConverter,
            leftContext,
            _liveConversionEnabled != FALSE,
            liveZenzCandidates,
            !HasInputScopeOverride(),rightContext))
    {
        return S_OK;
    }

    _ArmDeferredCandidateRefresh();
    if (_compositionState.IsAlphabeticPreeditActive() || _liveConversionEnabled != FALSE)
    {
        if (!_compositionState.BeginSegmentSelection())
        {
            _compositionPhase = _compositionState.GetPhase();
            return _UpdateCompositionText(ec, pContext);
        }

        if (shiftDown)
        {
            _compositionState.BeginRechunkSelection(_romajiConverter);
        }

        _compositionPhase = _compositionState.GetPhase();
        HRESULT hr = _UpdateCompositionText(ec, pContext);
        if (FAILED(hr))
        {
            return hr;
        }

        return _ShowCandidateList(ec, pContext);
    }

    _compositionPhase = _compositionState.GetPhase();
    return _UpdateCompositionText(ec, pContext);
}

//+---------------------------------------------------------------------------
//
// _HandleArrowKey
//
// Update the selection within a composition.
//
//----------------------------------------------------------------------------

HRESULT CTextService::_HandleArrowKey(TfEditCookie ec, ITfContext* pContext, WPARAM wParam)
{
    _pendingAlphabeticShift = FALSE;
    if (!_IsComposing() || _pComposition == NULL)
    {
        return S_FALSE;
    }

    CompositionPhase phase = _compositionState.GetPhase();
    if (IsShiftKeyDown() &&
        (phase == CompositionPhase::Converting ||
            phase == CompositionPhase::CandidateSelecting ||
            phase == CompositionPhase::RechunkSelecting))
    {
        return _HandleShiftArrowKey(ec, pContext, wParam);
    }

    if (phase == CompositionPhase::CandidateSelecting ||
        phase == CompositionPhase::RechunkSelecting)
    {
        bool moved = (wParam == VK_LEFT)
            ? _compositionState.MoveFocusLeft()
            : _compositionState.MoveFocusRight();
        _compositionPhase = _compositionState.GetPhase();
        if (!moved)
        {
            return S_OK;
        }
        return _UpdateCompositionText(ec, pContext);
    }

    if (phase == CompositionPhase::Converting)
    {
        return S_OK;
    }

    InputMode mode = _GetCompositionInputMode();

    if (wParam == VK_LEFT)
    {
        _compositionState.MoveLeft(mode, _romajiConverter);
    }
    else
    {
        _compositionState.MoveRight(mode, _romajiConverter);
    }

    return _UpdateCompositionText(ec, pContext);
}

//+---------------------------------------------------------------------------
//
// _InvokeKeyHandler
//
// This text service is interested in handling keystrokes to demonstrate the
// use the compositions. Some apps will cancel compositions if they receive
// keystrokes while a compositions is ongoing.
//
//----------------------------------------------------------------------------

HRESULT CTextService::_InvokeKeyHandler(ITfContext* pContext, WPARAM wParam, LPARAM lParam)
{
    CKeyHandlerEditSession* pEditSession;
    HRESULT hr = E_FAIL;

    // we'll insert a char ourselves in place of this keystroke
    if ((pEditSession = new CKeyHandlerEditSession(this, pContext, wParam, lParam)) == NULL)
        goto Exit;

    // we need a lock to do our work
    // nb: this method is one of the few places where it is legal to use
    // the TF_ES_SYNC flag
    hr = pContext->RequestEditSession(_tfClientId, pEditSession, TF_ES_SYNC | TF_ES_READWRITE, &hr);

    pEditSession->Release();

Exit:
    return hr;
}

HRESULT CTextService::_HandleKeymapCommand(TfEditCookie ec, ITfContext* pContext, const std::wstring& command, WPARAM wParam, LPARAM lParam)
{
    _pendingAlphabeticShift = FALSE;

    if (command == L"InsertCharacter")
    {
        return _HandleCharacterKey(ec, pContext, wParam, lParam);
    }
    if (command == L"ConvertToHiragana" || command == L"ConvertToFullKatakana" ||
        command == L"ConvertToHalfWidth")
    {
        if (!_IsComposing() || _compositionState.Empty()) return S_FALSE;
        const auto mode = command == L"ConvertToHiragana" ? InputMode::Hiragana :
            command == L"ConvertToFullKatakana" ? InputMode::FullwidthKatakana : InputMode::HalfwidthKatakana;
        _CloseCandidateList();
        _compositionState.SetAlphabeticPreeditActive(false);
        _compositionState.CancelConversion(mode, _romajiConverter);
        _compositionPhase = _compositionState.GetPhase();
        _explicitKana = true;
        return _UpdateCompositionText(ec, pContext);
    }
    if (command == L"Backspace")
    {
        return _HandleBackspaceKey(ec, pContext);
    }
    if (command == L"Delete")
    {
        return _HandleDeleteKey(ec, pContext);
    }
    if (command == L"Cancel")
    {
        return _HandleEscapeKey(ec, pContext);
    }
    if (command == L"Commit")
    {
        return _HandleReturnKey(ec, pContext);
    }
    if (command == L"Convert")
    {
        return _HandleSpaceKey(ec, pContext);
    }
    if (command == L"ConvertNext")
    {
        return _SelectNextCandidate(ec, pContext);
    }
    if (command == L"ConvertPrev")
    {
        return _SelectPrevCandidate(ec, pContext);
    }
    if (command == L"ConvertNextPage")
    {
        return _SelectNextCandidatePage(ec, pContext);
    }
    if (command == L"ConvertPrevPage")
    {
        return _SelectPrevCandidatePage(ec, pContext);
    }
    if (command == L"MoveCursorLeft")
    {
        return _HandleArrowKey(ec, pContext, VK_LEFT);
    }
    if (command == L"MoveCursorRight")
    {
        return _HandleArrowKey(ec, pContext, VK_RIGHT);
    }
    if (command == L"MoveCursorToBeginning" || command == L"SegmentFocusFirst")
    {
        if (!_IsComposing() || _pComposition == nullptr)
        {
            return S_FALSE;
        }
        const InputMode mode = _GetCompositionInputMode();
        bool moved = false;
        while (_compositionState.GetPhase() == CompositionPhase::Composing &&
               _compositionState.MoveLeft(mode, _romajiConverter))
        {
            moved = true;
        }
        while ((_compositionState.GetPhase() == CompositionPhase::Converting ||
                _compositionState.GetPhase() == CompositionPhase::CandidateSelecting ||
                _compositionState.GetPhase() == CompositionPhase::RechunkSelecting) &&
               _compositionState.MoveFocusLeft())
        {
            moved = true;
        }
        _compositionPhase = _compositionState.GetPhase();
        return moved ? _UpdateCompositionText(ec, pContext) : S_OK;
    }
    if (command == L"MoveCursorToEnd" || command == L"SegmentFocusLast")
    {
        if (!_IsComposing() || _pComposition == nullptr)
        {
            return S_FALSE;
        }
        const InputMode mode = _GetCompositionInputMode();
        bool moved = false;
        while (_compositionState.GetPhase() == CompositionPhase::Composing &&
               _compositionState.MoveRight(mode, _romajiConverter))
        {
            moved = true;
        }
        while ((_compositionState.GetPhase() == CompositionPhase::Converting ||
                _compositionState.GetPhase() == CompositionPhase::CandidateSelecting ||
                _compositionState.GetPhase() == CompositionPhase::RechunkSelecting) &&
               _compositionState.MoveFocusRight())
        {
            moved = true;
        }
        _compositionPhase = _compositionState.GetPhase();
        return moved ? _UpdateCompositionText(ec, pContext) : S_OK;
    }
    if (command == L"SegmentFocusLeft")
    {
        if (!_IsComposing() || _pComposition == nullptr)
        {
            return S_FALSE;
        }
        if (!_compositionState.MoveFocusLeft())
        {
            return S_OK;
        }
        _compositionPhase = _compositionState.GetPhase();
        return _UpdateCompositionText(ec, pContext);
    }
    if (command == L"SegmentFocusRight")
    {
        if (!_IsComposing() || _pComposition == nullptr)
        {
            return S_FALSE;
        }
        if (!_compositionState.MoveFocusRight())
        {
            return S_OK;
        }
        _compositionPhase = _compositionState.GetPhase();
        return _UpdateCompositionText(ec, pContext);
    }
    if (command == L"SegmentWidthShrink")
    {
        return _HandleShiftArrowKey(ec, pContext, VK_LEFT);
    }
    if (command == L"SegmentWidthExpand")
    {
        return _HandleShiftArrowKey(ec, pContext, VK_RIGHT);
    }
    if (command == L"ToggleAlphanumericMode")
    {
        return _HandleModeToggleKey(ec, pContext);
    }
    if (command == L"ToggleJisKana" || command == L"UseJisKana" || command == L"UseRomaji")
    {
        if (lParam & (1L << 30)) return S_OK;
        if (_IsComposing()) _HandleReturnKey(ec, pContext);
        _jisKana = command == L"ToggleJisKana" ? !_jisKana : command == L"UseJisKana";
        BYTE keys[256]{};
        if (GetKeyboardState(keys) && (keys[VK_KANA] & 1))
        {
            keys[VK_KANA] &= 0xfe;
            SetKeyboardState(keys);
        }
        SetUserInputMode(InputMode::Hiragana);
        _SetKeyboardOpen(TRUE);
        _UpdateLanguageBar();
        return S_OK;
    }
    if (command == L"IMEOn")
    {
        SetUserInputMode(InputMode::Hiragana);
        _SetKeyboardOpen(TRUE);
        _UpdateLanguageBar();
        return S_OK;
    }
    if (command == L"IMEOff" || command == L"CancelAndIMEOff")
    {
        if (command == L"CancelAndIMEOff" && _compositionState.GetPhase() != CompositionPhase::Idle)
        {
            _CancelConversion(ec, pContext);
            _CloseCandidateList();
        }
        if (command == L"IMEOff" && _IsComposing()) _HandleReturnKey(ec, pContext);
        _SetKeyboardOpen(FALSE);
        _UpdateLanguageBar();
        return S_OK;
    }

    return S_FALSE;
}

HRESULT CTextService::_HandleBackspaceKey(TfEditCookie ec, ITfContext* pContext)
{
    _pendingAlphabeticShift = FALSE;
    if (!_IsComposing() || _pComposition == nullptr)
    {
        return S_FALSE;
    }

    if (_compositionState.GetPhase() == CompositionPhase::Converting ||
        _compositionState.GetPhase() == CompositionPhase::CandidateSelecting ||
        _compositionState.GetPhase() == CompositionPhase::RechunkSelecting)
    {
        return _CancelConversion(ec, pContext);
    }

    InputMode mode = _GetCompositionInputMode();
    if (!_compositionState.Backspace(mode, _romajiConverter))
    {
        return S_OK;
    }

    if (_compositionState.Empty())
    {
        _ClearCompositionText(ec, pContext);
        _TerminateComposition(ec, pContext);
        return S_OK;
    }

    _compositionPhase = _compositionState.GetPhase();
    return _UpdateCompositionText(ec, pContext);
}

HRESULT CTextService::_HandleDeleteKey(TfEditCookie ec, ITfContext* pContext)
{
    _pendingAlphabeticShift = FALSE;
    if (!_IsComposing() || _pComposition == nullptr)
    {
        return S_FALSE;
    }

    if (_compositionState.GetPhase() == CompositionPhase::Converting ||
        _compositionState.GetPhase() == CompositionPhase::CandidateSelecting ||
        _compositionState.GetPhase() == CompositionPhase::RechunkSelecting)
    {
        return _CancelConversion(ec, pContext);
    }

    InputMode mode = _GetCompositionInputMode();
    if (!_compositionState.Delete(mode, _romajiConverter))
    {
        return S_OK;
    }

    if (_compositionState.Empty())
    {
        _ClearCompositionText(ec, pContext);
        _TerminateComposition(ec, pContext);
        return S_OK;
    }

    _compositionPhase = _compositionState.GetPhase();
    return _UpdateCompositionText(ec, pContext);
}

HRESULT CTextService::_HandleEscapeKey(TfEditCookie ec, ITfContext* pContext)
{
    _pendingAlphabeticShift = FALSE;
    if (_compositionState.GetPhase() == CompositionPhase::RechunkSelecting)
    {
        if (!_compositionState.CancelRechunkSelection())
        {
            return S_OK;
        }

        _compositionPhase = _compositionState.GetPhase();
        return _UpdateCompositionText(ec, pContext);
    }

    if (_compositionState.GetPhase() != CompositionPhase::Converting &&
        _compositionState.GetPhase() != CompositionPhase::CandidateSelecting)
    {
        if (_compositionState.GetPhase() == CompositionPhase::Composing)
        {
            _ClearCompositionText(ec, pContext);
            _TerminateComposition(ec, pContext);
        }
        return S_OK;
    }

    HRESULT hr = _CancelConversion(ec, pContext);
    _CloseCandidateList();
    return hr;
}

HRESULT CTextService::_HandleModeToggleKey(TfEditCookie ec, ITfContext* pContext)
{
    UNREFERENCED_PARAMETER(ec);
    UNREFERENCED_PARAMETER(pContext);

    DebugLog(L"[KeyHandler] F12 toggle executed before user=%d effective=%d\r\n",
        static_cast<int>(GetUserInputMode()),
        static_cast<int>(GetEffectiveInputMode()));
    ToggleInputMode();
    _SetKeyboardOpen(TRUE);
    _UpdateLanguageBar();
    DebugLog(L"[KeyHandler] F12 toggle executed after user=%d effective=%d\r\n",
        static_cast<int>(GetUserInputMode()),
        static_cast<int>(GetEffectiveInputMode()));
    return S_OK;
}



HRESULT CTextService::_HandleEnglishGrammar(TfEditCookie ec,ITfContext* pContext) {
    if(!_IsKeyboardOpen()||HasInputScopeOverride()||_IsComposing()||_compositionState.GetPhase()!=CompositionPhase::Idle||!pContext)return S_FALSE;
    TF_SELECTION sel{};ULONG count=0;if(pContext->GetSelection(ec,TF_DEFAULT_SELECTION,1,&sel,&count)!=S_OK||count!=1||!sel.range)return S_FALSE;
    BOOL empty=FALSE;ITfRange* range=nullptr;auto hr=sel.range->IsEmpty(ec,&empty);if(SUCCEEDED(hr)&&empty)hr=sel.range->Clone(&range);sel.range->Release();if(FAILED(hr)||!range)return S_FALSE;
    LONG shifted=0;WCHAR buf[512];ULONG got=0;hr=range->ShiftStart(ec,-512,&shifted,nullptr);if(FAILED(hr)||shifted>=0||range->GetText(ec,0,buf,512,&got)!=S_OK||got!=static_cast<ULONG>(-shifted)){range->Release();return S_FALSE;}
    if (!_EnsureConverter()) { range->Release(); return S_FALSE; }
    std::wstring before(buf,got);auto rule=_kanaKanjiConverter->GrammarRule(before,shifted>-512);if(!rule){range->Release();return S_FALSE;}
    // Restrict the edit to the exact verb span, recheck the original to avoid stale replacements.
    LONG moved=0;if(range->ShiftEnd(ec,-static_cast<LONG>(before.size()-rule->end),&moved,nullptr)!=S_OK||moved!=-static_cast<LONG>(before.size()-rule->end)){range->Release();return S_FALSE;}
    if(range->ShiftStart(ec,static_cast<LONG>(rule->start),&moved,nullptr)!=S_OK||moved!=static_cast<LONG>(rule->start)){range->Release();return S_FALSE;}
    WCHAR check[512];ULONG n=0;if(range->GetText(ec,0,check,512,&n)!=S_OK||std::wstring(check,n)!=rule->original){range->Release();return S_FALSE;}
    hr=range->SetText(ec,0,rule->replacement.c_str(),static_cast<LONG>(rule->replacement.size()));range->Release();return hr;
}
