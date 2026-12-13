//////////////////////////////////////////////////////////////////////
//
//  THIS CODE AND INFORMATION IS PROVIDED "AS IS" WITHOUT WARRANTY OF
//  ANY KIND, EITHER EXPRESSED OR IMPLIED, INCLUDING BUT NOT LIMITED
//  TO THE IMPLIED WARRANTIES OF MERCHANTABILITY AND/OR FITNESS FOR A
//  PARTICULAR PURPOSE.
//
//  TextService.h
//
//          CTextService declaration.
//
//////////////////////////////////////////////////////////////////////

#ifndef TEXTSERVICE_H
#define TEXTSERVICE_H

#include <cstdint>
#include <chrono>
#include <condition_variable>
#include <msctf.h>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "CompositionState.h"
#include "ComposingText.h"
#include "InputModeState.h"
#include "InputScopeEvaluator.h"
#include "KanaKanjiConverter.h"
#include "KeymapStore.h"
#include "RomajiKanaConverter.h"

class CLangBarItemButton;
class CCandidateList;

class CTextService : public ITfTextInputProcessorEx,
    public ITfThreadMgrEventSink,
    public ITfThreadFocusSink,
    public ITfCompartmentEventSink,
    public ITfTextEditSink,
    public ITfKeyEventSink,
    public ITfCompositionSink,
    public ITfDisplayAttributeProvider
{
public:
    CTextService();
    ~CTextService();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj);
    STDMETHODIMP_(ULONG) AddRef(void);
    STDMETHODIMP_(ULONG) Release(void);

    // ITfTextInputProcessor
    STDMETHODIMP Activate(ITfThreadMgr* pThreadMgr, TfClientId tfClientId);
    STDMETHODIMP Deactivate();

    // ITfTextInputProcessorEx
    STDMETHODIMP ActivateEx(ITfThreadMgr* pThreadMgr, TfClientId tfClientId, DWORD dwFlags);

    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr* pDocMgr);
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr* pDocMgr);
    STDMETHODIMP OnSetFocus(ITfDocumentMgr* pDocMgrFocus, ITfDocumentMgr* pDocMgrPrevFocus);
    STDMETHODIMP OnPushContext(ITfContext* pContext);
    STDMETHODIMP OnPopContext(ITfContext* pContext);
    STDMETHODIMP OnSetThreadFocus();
    STDMETHODIMP OnKillThreadFocus();
    STDMETHODIMP OnChange(REFGUID rguid);

    // ITfTextEditSink
    STDMETHODIMP OnEndEdit(ITfContext* pContext, TfEditCookie ecReadOnly, ITfEditRecord* pEditRecord);

    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(BOOL fForeground);
    STDMETHODIMP OnTestKeyDown(ITfContext* pContext, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnKeyDown(ITfContext* pContext, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnTestKeyUp(ITfContext* pContext, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnKeyUp(ITfContext* pContext, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnPreservedKey(ITfContext* pContext, REFGUID rguid, BOOL* pfEaten);

    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite, ITfComposition* pComposition);

    // ITfDisplayAttributeProvider
    STDMETHODIMP EnumDisplayAttributeInfo(IEnumTfDisplayAttributeInfo** ppEnum);
    STDMETHODIMP GetDisplayAttributeInfo(REFGUID guidInfo, ITfDisplayAttributeInfo** ppInfo);

    // CClassFactory factory callback
    static HRESULT CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObj);

    ITfThreadMgr* _GetThreadMgr() { return _pThreadMgr; }
    TfClientId    _GetClientId() { return _tfClientId; }
    ITfComposition* _GetComposition() { return _pComposition; }
    CCandidateList* _GetCandidateList() { return _pCandidateList; }
    CompositionState& _GetCompositionState() { return _compositionState; }
    const CompositionState& _GetCompositionState() const { return _compositionState; }

    // utility function for compartment
    BOOL    _IsKeyboardDisabled();
    BOOL    _IsKeyboardOpen() const;
    wchar_t _JisKanaCharacter(WPARAM key, LPARAM flags) const;
    HRESULT _SetKeyboardOpen(BOOL fOpen);

    // ★ LanguageBar からも使うコンパートメント更新ヘルパー（public にする）★
    HRESULT _SetCompartment(REFGUID rguid, const VARIANT* pvar);

    // functions for the composition object.
    void _StartComposition(ITfContext* pContext);
    void _EndComposition(ITfContext* pContext);
    void _TerminateComposition(TfEditCookie ec, ITfContext* pContext);
    BOOL _IsComposing();
    void _SetComposition(ITfComposition* pComposition);
    HRESULT _UpdateCompositionText(TfEditCookie ec, ITfContext* pContext);
    HRESULT _ClearCompositionText(TfEditCookie ec, ITfContext* pContext);
    void _ResetCompositionState();

    // key event handlers.
    HRESULT _HandleCharacterKey(TfEditCookie ec, ITfContext* pContext, WPARAM wParam, LPARAM lParam);
    HRESULT _HandleShiftKey(TfEditCookie ec, ITfContext* pContext);
    HRESULT _HandleArrowKey(TfEditCookie ec, ITfContext* pContext, WPARAM wParam);
    HRESULT _HandleShiftArrowKey(TfEditCookie ec, ITfContext* pContext, WPARAM wParam);
    HRESULT _HandleReturnKey(TfEditCookie ec, ITfContext* pContext);
    HRESULT _HandleZeroQuery(TfEditCookie ec, ITfContext* pContext);
    HRESULT _HandleEnglishGrammar(TfEditCookie ec, ITfContext* pContext);
    HRESULT _HandleSpaceKey(TfEditCookie ec, ITfContext* pContext);
    HRESULT _HandleBackspaceKey(TfEditCookie ec, ITfContext* pContext);
    HRESULT _HandleDeleteKey(TfEditCookie ec, ITfContext* pContext);
    HRESULT _HandleEscapeKey(TfEditCookie ec, ITfContext* pContext);
    HRESULT _HandleModeToggleKey(TfEditCookie ec, ITfContext* pContext);
    HRESULT _SelectNextCandidate(TfEditCookie ec, ITfContext* pContext);
    HRESULT _SelectPrevCandidate(TfEditCookie ec, ITfContext* pContext);
    HRESULT _SelectNextCandidatePage(TfEditCookie ec, ITfContext* pContext);
    HRESULT _SelectPrevCandidatePage(TfEditCookie ec, ITfContext* pContext);
    HRESULT _SelectFirstCandidate(TfEditCookie ec, ITfContext* pContext);
    HRESULT _SelectLastCandidate(TfEditCookie ec, ITfContext* pContext);
    HRESULT _CommitCurrentCandidate(TfEditCookie ec, ITfContext* pContext);
    void _LearnExplicitCommit(TfEditCookie ec, bool explicitChoice);
    HRESULT _CancelConversion(TfEditCookie ec, ITfContext* pContext);
    HRESULT _ShowCandidateList(TfEditCookie ec, ITfContext* pContext);
    void _CloseCandidateList();

    HRESULT _InvokeKeyHandler(ITfContext* pContext, WPARAM wParam, LPARAM lParam);
    HRESULT _HandleKeymapCommand(TfEditCookie ec, ITfContext* pContext, const std::wstring& command, WPARAM wParam, LPARAM lParam);
    bool _TryGetKeymapCommand(WPARAM wParam, LPARAM lParam, std::wstring* command) const;

    void  _ClearCompositionDisplayAttributes(TfEditCookie ec, ITfContext* pContext);
    BOOL  _SetCompositionDisplayAttributes(TfEditCookie ec, ITfContext* pContext, TfGuidAtom gaDisplayAttribute);
    BOOL  _InitDisplayAttributeGuidAtom();

    // 入力モードの操作
    void SetUserInputMode(InputMode mode);
    InputMode GetUserInputMode() const;
    InputMode GetEffectiveInputMode() const;
    void SetLiveConversionEnabled(BOOL enabled);
    BOOL IsLiveConversionEnabled() const;
    int GetCandidatePageSize() const;
    BOOL HasInputScopeOverride() const;
    void SetInputScopeOverride(InputMode mode);
    void ClearInputScopeOverride();

    // 既存呼び出し用の互換アクセサ
    void SetInputMode(InputMode mode) { SetUserInputMode(mode); }
    void ToggleInputMode()
    {
        if (GetUserInputMode() == InputMode::Hiragana)
        {
            SetUserInputMode(InputMode::DirectInput);
        }
        else
        {
            SetUserInputMode(InputMode::Hiragana);
        }
    }

    InputMode GetInputMode() const { return GetEffectiveInputMode(); }

    void SetCompositionPhase(CompositionPhase phase);
    CompositionPhase GetCompositionPhase() const;

    // InputScope 評価用の内部ヘルパー。
    // TSF の read edit session から呼ばれるため public に公開する。
    void _ApplyInputScopeOverride(ITfContext* pContext, TfEditCookie ec);
    void _MarkInternalEdit();
    InputMode _GetCompositionInputMode() const;
    void _ApplyCompletedLiveConversionPreview();
    void _PollDeferredCandidates();
    bool _EnsureConverter();
    void _ArmDeferredCandidateRefresh();
    void _CancelDeferredCandidateRefresh();
    void _PaintLiveConversionSourceView(HDC hdc, const RECT& bounds) const;
    void _UpdateLiveConversionSourceViewFromRect(const RECT& rc);

private:
    BOOL _InitLiveConversionAsync();
    void _UninitLiveConversionAsync();
    void _QueueLiveConversionRequest(const std::wstring& reading, const std::wstring& leftContext,const std::wstring& rightContext);
    void _CancelLiveConversionRequests();
    bool _CanUseLiveConversionPreview() const;
    BOOL _InitLiveConversionSourceView();
    void _UninitLiveConversionSourceView();
    void _HideLiveConversionSourceView();
    void _RequestLiveConversionSourceViewUpdate(ITfContext* pContext, ITfRange* pRangeComposition);
    bool _IsLiveConversionBusyForCurrentReading(const std::wstring& reading);
    std::wstring _GetLeftContextText(TfEditCookie ec, ITfRange* pRangeComposition) const;
    std::wstring _GetRightContextText(TfEditCookie ec, ITfRange* pRangeComposition) const;
    void _ReloadSettings(bool initializeConverter = false);

    // initialize and uninitialize ThreadMgrEventSink.
    BOOL _InitThreadMgrEventSink();
    void _UninitThreadMgrEventSink();
    BOOL _InitThreadFocusSink();
    void _UninitThreadFocusSink();
    BOOL _InitCompartmentEventSink();
    void _UninitCompartmentEventSink();

    // initialize TextEditSink.
    BOOL _InitTextEditSink(ITfDocumentMgr* pDocMgr);

    // initialize and uninitialize LanguageBar Item.
    BOOL _InitLanguageBar();
    void _UninitLanguageBar();
    void _UpdateLanguageBar();
    void _UpdateLanguageBarCompartments();

    // initialize and uninitialize KeyEventSink.
    BOOL _InitKeyEventSink();
    void _UninitKeyEventSink();

    // initialize and uninitialize PreservedKey.
    BOOL _InitPreservedKey();
    void _UninitPreservedKey();

    // utility function for KeyEventSink
    BOOL _IsKeyEaten(ITfContext* pContext, WPARAM wParam, LPARAM lParam);
    std::wstring _GetKeymapStatus() const;
    void _UpdateInputScopeForDocumentMgr(ITfDocumentMgr* pDocMgr);
    void _KeyboardOpenCloseChanged();
    void _KeyboardInputConversionChanged();

    //
    // state
    //
    ITfThreadMgr* _pThreadMgr;
    TfClientId    _tfClientId;

    // The cookie of ThreadMgrEventSink
    DWORD _dwThreadMgrEventSinkCookie;
    DWORD _dwThreadFocusSinkCookie;
    DWORD _dwCompartmentEventSinkOpenCloseCookie;
    DWORD _dwCompartmentEventSinkInputmodeConversionCookie;

    //
    // private variables for TextEditSink
    //
    ITfContext* _pTextEditSinkContext;
    DWORD       _dwTextEditSinkCookie;

    // LangBar items
    CLangBarItemButton* _pLangBarItemBrand; // ブランドアイコン
    CLangBarItemButton* _pLangBarItemMode;  // IME モードアイコン

    // the current composition object.
    ITfComposition* _pComposition;

    // guidatom for the display attibute.
    TfGuidAtom _gaDisplayAttributeInput;
    TfGuidAtom _gaDisplayAttributeConverted;
    TfGuidAtom _gaDisplayAttributeFocusedConverted;

    // the candidate list object.
    CCandidateList* _pCandidateList;

    CompositionState    _compositionState;
    ComposingText       _composingText;
    InputModeState      _inputModeState;
    InputScopeEvaluator _inputScopeEvaluator;
    std::wstring _converterSettingsSignature;
    std::unique_ptr<KanaKanjiConverter> _kanaKanjiConverter;
    RomajiKanaConverter _romajiConverter;
    BOOL _liveConversionEnabled;
    BOOL _liveConversionSourceViewEnabled;
    int _candidatePageSize;
    BOOL _pendingAlphabeticShift;
    bool _jisKana = false;
    bool _jisKanaDefault = false;
    bool _explicitKana = false;
    HWND _liveConversionWindow;
    HWND _liveConversionSourceViewWindow;
    std::thread _liveConversionWorker;
    std::shared_ptr<const KanaKanjiConverter> _liveConversionConverter; // immutable generation snapshot; guarded by _liveConversionMutex
    std::mutex _liveConversionMutex;
    std::condition_variable _liveConversionCv;
    bool _liveConversionWorkerRunning;
    bool _liveConversionHasPendingRequest;
    int _liveConversionActiveJobs;
    std::wstring _liveConversionPendingReading;
    std::wstring _liveConversionPendingLeftContext;
    std::wstring _liveConversionPendingRightContext;
    std::wstring _liveConversionLatestRequestedReading;
    std::wstring _liveConversionLatestRequestedLeftContext;
    std::wstring _liveConversionLatestRequestedRightContext;
    std::chrono::steady_clock::time_point _liveConversionLatestRequestedAt;
    std::wstring _liveConversionCompletedReading;
    std::wstring _liveConversionCompletedLeftContext;
    std::wstring _liveConversionCompletedRightContext;
    std::vector<ConversionCandidate> _liveConversionCompletedCandidates;
    std::uint64_t _liveConversionLatestRequestedVersion;
    std::uint64_t _liveConversionCompletedVersion;
    bool _liveConversionCompletedIsFinal;
    std::wstring _liveZenzCandidateReading;
    std::wstring _liveZenzCandidateLeftContext;
    std::wstring _liveZenzCandidateRightContext;
    std::wstring _liveZenzCandidateSurface;
    std::uint64_t _liveZenzCandidateVersion;
    bool _liveZenzCandidateHasFinal;
    std::wstring _liveConversionSourceViewText;
    bool _liveConversionSourceViewBusy;
    SumireKeymap::RuntimeKeymap _keymap;

    // 現在の composition セッション段階
    CompositionPhase _compositionPhase;
    LONG _pendingInternalEdits;

    LONG _cRef;     // COM ref count
};

#endif // TEXTSERVICE_H

