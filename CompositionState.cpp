#include "AndroidNumberReading.h"
#include "CompositionState.h"
#include "JisKana.h"
#include "AndroidUserDictionary.h"

#include <algorithm>
#include <cwctype>

#include "KanaKanjiConverter.h"
#include "RomajiKanaConverter.h"
#include "DeferredRequestScope.h"
#include "DeferredCandidateOrder.h"
#include "AndroidLayer2Merge.h"

namespace
{
const std::vector<std::wstring>& EmptyCandidates()
{
    static const std::vector<std::wstring> kEmptyCandidates;
    return kEmptyCandidates;
}

const std::vector<ConversionCandidate>& EmptyConversionCandidates()
{
    static const std::vector<ConversionCandidate> kEmptyConversionCandidates;
    return kEmptyConversionCandidates;
}

const std::vector<CompositionState::CandidateItem>& EmptyCandidateItems()
{
    static const std::vector<CompositionState::CandidateItem> kEmptyCandidateItems;
    return kEmptyCandidateItems;
}

const std::vector<CompositionState::RechunkOption>& EmptyRechunkOptions()
{
    static const std::vector<CompositionState::RechunkOption> kEmptyRechunkOptions;
    return kEmptyRechunkOptions;
}

void AppendUniqueCandidate(std::vector<std::wstring>* candidates, const std::wstring& candidate)
{
    if (candidate.empty())
    {
        return;
    }

    for (const std::wstring& existing : *candidates)
    {
        if (existing == candidate)
        {
            return;
        }
    }

    candidates->push_back(candidate);
}

int FindCandidateIndex(const std::vector<std::wstring>& candidates, const std::wstring& value)
{
    for (size_t index = 0; index < candidates.size(); ++index)
    {
        if (candidates[index] == value)
        {
            return static_cast<int>(index);
        }
    }

    return -1;
}

int FindSegmentIndexByStart(const std::vector<CompositionState::Segment>& segments, LONG start)
{
    for (size_t index = 0; index < segments.size(); ++index)
    {
        if (segments[index].start == start)
        {
            return static_cast<int>(index);
        }
    }

    return -1;
}

int FindSegmentIndexByEnd(const std::vector<CompositionState::Segment>& segments, LONG end)
{
    for (size_t index = 0; index < segments.size(); ++index)
    {
        if (segments[index].end == end)
        {
            return static_cast<int>(index);
        }
    }

    return -1;
}

std::wstring JoinSurfaceRange(
    const std::vector<BunsetsuConversion>& bunsetsu,
    size_t startIndex,
    size_t endIndexExclusive)
{
    std::wstring surface;
    for (size_t index = startIndex; index < endIndexExclusive; ++index)
    {
        surface += bunsetsu[index].surface;
    }
    return surface;
}

void AppendUniqueCandidateItem(
    std::vector<CompositionState::CandidateItem>* candidateItems,
    const CompositionState::CandidateItem& candidateItem)
{
    if (candidateItem.displayText.empty() || candidateItems == nullptr)
    {
        return;
    }

    for (const CompositionState::CandidateItem& existing : *candidateItems)
    {
        if (existing.startSegmentIndex == candidateItem.startSegmentIndex &&
            existing.endSegmentIndex == candidateItem.endSegmentIndex &&
            existing.displayText == candidateItem.displayText)
        {
            return;
        }
    }

    candidateItems->push_back(candidateItem);
}

bool HasDifferentSegmentation(
    const std::vector<CompositionState::Segment>& currentSegments,
    int replaceSegmentStart,
    int replaceSegmentEnd,
    const std::vector<CompositionState::Segment>& replacementSegments)
{
    const size_t currentCount = static_cast<size_t>(replaceSegmentEnd - replaceSegmentStart + 1);
    if (currentCount != replacementSegments.size())
    {
        return true;
    }

    for (size_t index = 0; index < currentCount; ++index)
    {
        const CompositionState::Segment& current = currentSegments[static_cast<size_t>(replaceSegmentStart) + index];
        const CompositionState::Segment& replacement = replacementSegments[index];
        if (current.start != replacement.start || current.end != replacement.end)
        {
            return true;
        }
    }

    return false;
}

std::wstring BuildRechunkLabel(const std::vector<CompositionState::Segment>& segments)
{
    std::wstring label;
    for (size_t index = 0; index < segments.size(); ++index)
    {
        if (!label.empty())
        {
            label += L" / ";
        }

        label += segments[index].rawText;
    }

    return label;
}

std::wstring ToLowerAscii(const std::wstring& text)
{
    std::wstring result = text;
    for (wchar_t& ch : result)
    {
        ch = static_cast<wchar_t>(towlower(ch));
    }

    return result;
}

std::wstring ToUpperAscii(const std::wstring& text)
{
    std::wstring result = text;
    for (wchar_t& ch : result)
    {
        ch = static_cast<wchar_t>(towupper(ch));
    }

    return result;
}
}

CompositionState::CompositionState()
{
    Reset();
}

void CompositionState::Reset()
{
    _rawInput.clear();
    _reading.clear();
    _preedit.clear();
    _liveConversionText.clear();
    _liveConversionCursor = 0;
    _liveConversionCandidates.clear();
    _liveConversionReadingCache.clear();
    _alphabeticPreeditActive = false;
    _zeroQueryActive = false;
    _rawCursor = 0;
    _caretPosition = 0;
    _preeditCursor = 0;
    _boundaries.clear();
    ResetConversionSession();
    _phase = CompositionPhase::Idle;
    _legacyBuffer.Reset();
}

void CompositionState::Begin()
{
    if (_phase == CompositionPhase::Idle)
    {
        _phase = CompositionPhase::Composing;
    }
}

void CompositionState::InsertRawChar(WCHAR ch, InputMode mode, const RomajiKanaConverter& converter)
{
    SyncRawCursorFromCaret(mode, converter);

    if (_rawCursor < 0)
    {
        _rawCursor = 0;
    }
    if (_rawCursor > static_cast<LONG>(_rawInput.size()))
    {
        _rawCursor = static_cast<LONG>(_rawInput.size());
    }

    const wchar_t combined = _rawCursor > 0 ? JisKana::Combine(_rawInput[_rawCursor - 1], ch) : 0;
    if (combined)
        _rawInput[_rawCursor - 1] = combined;
    else
    {
        _rawInput.insert(_rawInput.begin() + _rawCursor, ch);
        ++_rawCursor;
    }
    ResetConversionSession();
    _phase = CompositionPhase::Composing;
    RebuildTexts(mode, converter);
}

bool CompositionState::Backspace(InputMode mode, const RomajiKanaConverter& converter)
{
    SyncRawCursorFromCaret(mode, converter);

    if (_rawInput.empty() || _rawCursor <= 0)
    {
        return false;
    }

    LONG eraseStart = _rawCursor - 1;
    if (mode == InputMode::Hiragana ||
        mode == InputMode::HalfwidthKatakana ||
        mode == InputMode::FullwidthKatakana)
    {
        const LONG targetCaret = (_caretPosition > 0) ? (_caretPosition - 1) : 0;
        eraseStart = RawCursorFromVisibleCursor(_rawInput, targetCaret, mode, converter);
    }

    if (eraseStart < 0)
    {
        eraseStart = 0;
    }
    if (eraseStart >= _rawCursor)
    {
        eraseStart = _rawCursor - 1;
    }

    _rawInput.erase(_rawInput.begin() + eraseStart, _rawInput.begin() + _rawCursor);
    _rawCursor = eraseStart;
    ResetConversionSession();
    _phase = _rawInput.empty() ? CompositionPhase::Idle : CompositionPhase::Composing;
    RebuildTexts(mode, converter);

    return true;
}

bool CompositionState::Delete(InputMode mode, const RomajiKanaConverter& converter)
{
    SyncRawCursorFromCaret(mode, converter);

    if (_rawInput.empty() || _rawCursor >= static_cast<LONG>(_rawInput.size()))
    {
        return false;
    }

    LONG eraseEnd = _rawCursor + 1;
    if (mode == InputMode::Hiragana ||
        mode == InputMode::HalfwidthKatakana ||
        mode == InputMode::FullwidthKatakana)
    {
        const LONG currentCaret = std::max<LONG>(0, _caretPosition);
        const LONG nextCaret = std::min<LONG>(
            static_cast<LONG>(BuildPreeditText(_rawInput, mode, converter).size()),
            currentCaret + 1);
        eraseEnd = RawCursorFromVisibleCursor(_rawInput, nextCaret, mode, converter);
        if (eraseEnd <= _rawCursor)
        {
            eraseEnd = _rawCursor + 1;
        }
    }

    if (eraseEnd > static_cast<LONG>(_rawInput.size()))
    {
        eraseEnd = static_cast<LONG>(_rawInput.size());
    }

    _rawInput.erase(_rawInput.begin() + _rawCursor, _rawInput.begin() + eraseEnd);
    ResetConversionSession();
    _phase = _rawInput.empty() ? CompositionPhase::Idle : CompositionPhase::Composing;
    RebuildTexts(mode, converter);

    return true;
}

bool CompositionState::MoveLeft(InputMode mode, const RomajiKanaConverter& converter)
{
    if (_phase == CompositionPhase::Converting ||
        _phase == CompositionPhase::CandidateSelecting ||
        _phase == CompositionPhase::RechunkSelecting)
    {
        return MoveFocusLeft();
    }

    if (_caretPosition <= 0)
    {
        _caretPosition = 0;
        SyncRawCursorFromCaret(mode, converter);
        RebuildTexts(mode, converter);
        return false;
    }

    --_caretPosition;
    SyncRawCursorFromCaret(mode, converter);
    RebuildTexts(mode, converter);
    return true;
}

bool CompositionState::MoveRight(InputMode mode, const RomajiKanaConverter& converter)
{
    if (_phase == CompositionPhase::Converting ||
        _phase == CompositionPhase::CandidateSelecting ||
        _phase == CompositionPhase::RechunkSelecting)
    {
        return MoveFocusRight();
    }

    const LONG end = static_cast<LONG>(BuildPreeditText(_rawInput, mode, converter).size());
    if (_caretPosition >= end)
    {
        _caretPosition = end;
        SyncRawCursorFromCaret(mode, converter);
        RebuildTexts(mode, converter);
        return false;
    }

    ++_caretPosition;
    SyncRawCursorFromCaret(mode, converter);
    RebuildTexts(mode, converter);
    return true;
}

bool CompositionState::Empty() const
{
    return _rawInput.empty();
}

bool CompositionState::HasCandidates() const
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        return !_conversionSession.rechunkOptions.empty();
    }

    const Segment* segment = GetFocusedSegment();
    return segment != nullptr && !segment->candidates.empty();
}

const std::wstring& CompositionState::GetRawInput() const
{
    return _rawInput;
}

const std::wstring& CompositionState::GetReading() const
{
    return _reading;
}

const std::wstring& CompositionState::GetPreedit() const
{
    return !_liveConversionText.empty() ? _liveConversionText : _preedit;
}

const std::vector<LONG>& CompositionState::GetBoundaries() const
{
    return _boundaries;
}

LONG CompositionState::GetRawCursor() const
{
    return _rawCursor;
}

LONG CompositionState::GetCaretPosition() const
{
    return _caretPosition;
}

LONG CompositionState::GetPreeditCursor() const
{
    return !_liveConversionText.empty() ? _liveConversionCursor : _preeditCursor;
}

void CompositionState::SetPhase(CompositionPhase phase)
{
    _phase = phase;
}

CompositionPhase CompositionState::GetPhase() const
{
    return _phase;
}

void CompositionState::RefreshLiveConversionPreview(
    const KanaKanjiConverter& kanaKanjiConverter,
    InputMode mode,
    const RomajiKanaConverter& converter,
    bool enabled)
{
    if (!enabled ||
        _phase != CompositionPhase::Composing ||
        _rawInput.empty() ||
        _caretPosition < static_cast<LONG>(_preedit.size()) ||
        mode != InputMode::Hiragana ||
        _alphabeticPreeditActive)
    {
        ClearLiveConversionPreview();
        SyncLegacyBuffer();
        return;
    }

    if (_liveConversionReadingCache == _reading && !_liveConversionText.empty())
    {
        SyncLegacyBuffer();
        return;
    }

    KanaKanjiConverter::ConvertOptions convertOptions;
    convertOptions.useZenz = kanaKanjiConverter.IsZenzEnabled();
    convertOptions.zenzOnly = convertOptions.useZenz;
    const ConversionResult result = kanaKanjiConverter.Convert(_reading, convertOptions);
    _liveConversionCandidates = result.candidates;
    _liveConversionReadingCache = _reading;
    if (_liveConversionCandidates.empty() || _liveConversionCandidates[0].surface.empty())
    {
        ClearLiveConversionPreview();
        SyncLegacyBuffer();
        return;
    }

    _liveConversionText = _liveConversionCandidates[0].surface;
    _liveConversionCursor = static_cast<LONG>(_liveConversionText.size());
    SyncLegacyBuffer();
}

bool CompositionState::HasLiveConversionPreview() const
{
    return !_liveConversionText.empty();
}

bool CompositionState::HasLiveConversionPreviewForCurrentReading() const
{
    return !_liveConversionText.empty() && _liveConversionReadingCache == _reading;
}

void CompositionState::ApplyLiveConversionPreview(
    const std::wstring& reading,
    const std::vector<ConversionCandidate>& candidates)
{
    if (_phase != CompositionPhase::Composing ||
        _alphabeticPreeditActive ||
        reading != _reading ||
        _caretPosition < static_cast<LONG>(_preedit.size()) ||
        candidates.empty() ||
        candidates[0].surface.empty())
    {
        ClearLiveConversionPreview();
        SyncLegacyBuffer();
        return;
    }

    _liveConversionReadingCache = reading;
    _liveConversionCandidates = candidates;
    _liveConversionText = candidates[0].surface;
    _liveConversionCursor = static_cast<LONG>(_liveConversionText.size());
    SyncLegacyBuffer();
}

void CompositionState::ClearLiveConversionPreviewState()
{
    ClearLiveConversionPreview();
    SyncLegacyBuffer();
}

void CompositionState::SetAlphabeticPreeditActive(bool active)
{
    _alphabeticPreeditActive = active;
    if (active)
    {
        ClearLiveConversionPreview();
    }
    SyncLegacyBuffer();
}

bool CompositionState::IsAlphabeticPreeditActive() const
{
    return _alphabeticPreeditActive;
}

const std::vector<std::wstring>& CompositionState::GetCandidates() const
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        return !_conversionSession.rechunkLabels.empty()
            ? _conversionSession.rechunkLabels
            : EmptyCandidates();
    }

    const Segment* segment = GetFocusedSegment();
    return (segment != nullptr) ? segment->candidates : EmptyCandidates();
}

const std::vector<ConversionCandidate>& CompositionState::GetConversionCandidates() const
{
    return !_conversionSession.candidatePaths.empty()
        ? _conversionSession.candidatePaths
        : EmptyConversionCandidates();
}

const std::vector<CompositionState::CandidateItem>& CompositionState::GetCandidateItems() const
{
    return !_conversionSession.candidateItems.empty()
        ? _conversionSession.candidateItems
        : EmptyCandidateItems();
}

const std::vector<CompositionState::RechunkOption>& CompositionState::GetRechunkOptions() const
{
    return !_conversionSession.rechunkOptions.empty()
        ? _conversionSession.rechunkOptions
        : EmptyRechunkOptions();
}

bool CompositionState::StartConversion(
    const KanaKanjiConverter& kanaKanjiConverter,
    InputMode mode,
    const RomajiKanaConverter& converter,
    const std::wstring& leftContext,
    bool liveConversionEnabled,
    const std::vector<ConversionCandidate>& preferredCandidates,
    bool allowAi,const std::wstring& rightContext)
{
    if (_rawInput.empty())
    {
        return false;
    }

    CancelDeferredCandidates();
    DeferredRequestScope deferred(DeferredRequestScope::NewId());
    DeferredConversion pending;
    pending.id=deferred.id;pending.token=deferred.token;pending.deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    pending.raw=_rawInput;pending.reading=_reading;pending.left=leftContext;pending.right=rightContext;pending.alphabetic=_alphabeticPreeditActive;
    SyncRawCursorFromCaret(mode, converter);

    ConversionSession session;
    session.originalCaretPosition = _caretPosition;

    if (_alphabeticPreeditActive)
    {
        const std::wstring halfMixed = _rawInput;
        const std::wstring fullMixed = ToFullwidth(_rawInput);
        const std::wstring halfLower = ToLowerAscii(_rawInput);
        const std::wstring fullLower = ToFullwidth(halfLower);
        const std::wstring halfUpper = ToUpperAscii(_rawInput);
        const std::wstring fullUpper = ToFullwidth(halfUpper);

        Segment segment;
        segment.start = 0;
        segment.end = static_cast<LONG>(_rawInput.size());
        segment.rawText = _rawInput;
        if (allowAi)
            for (const auto& row : AndroidUserDictionary::MatchTemplates(_rawInput))
                AppendUniqueCandidate(&segment.candidates, row.word);
        for(const auto& f:android_number::digitForms(_rawInput)) AppendUniqueCandidate(&segment.candidates,f.surface);
        if(allowAi) for(const auto& utility : kanaKanjiConverter.UtilityCandidates(_rawInput)) AppendUniqueCandidate(&segment.candidates, utility);
        AppendUniqueCandidate(&segment.candidates, halfMixed);
        for(const auto& english : kanaKanjiConverter.EnglishCandidates(_rawInput)) AppendUniqueCandidate(&segment.candidates, english);
        AppendUniqueCandidate(&segment.candidates, fullMixed);
        AppendUniqueCandidate(&segment.candidates, halfLower);
        AppendUniqueCandidate(&segment.candidates, fullLower);
        AppendUniqueCandidate(&segment.candidates, halfUpper);
        AppendUniqueCandidate(&segment.candidates, fullUpper);
        if(allowAi) { pending.translationSource=_rawInput; AppendUniqueCandidate(&segment.candidates,kanaKanjiConverter.GrammarExplicit(_rawInput)); AppendUniqueCandidate(&segment.candidates,kanaKanjiConverter.TranslateExplicit(_rawInput)); }
        segment.candidates.erase(std::remove_if(segment.candidates.begin(),segment.candidates.end(),[&](const auto& c){return kanaKanjiConverter.IsBlockedCandidate(_rawInput,c);}),segment.candidates.end());
        if(segment.candidates.empty()) segment.candidates.push_back(_rawInput);
        segment.selectedCandidateIndex = 0;
        segment.currentDisplayText = segment.candidates[0];
        session.segments.push_back(segment);

        BunsetsuConversion bunsetsu;
        bunsetsu.start = 0;
        bunsetsu.length = static_cast<int>(_rawInput.size());
        bunsetsu.reading = _rawInput;
        bunsetsu.surface = segment.currentDisplayText;
        bunsetsu.alternatives = segment.candidates;

        ConversionCandidate candidate;
        candidate.surface = segment.currentDisplayText;
        candidate.reading = _rawInput;
        candidate.bunsetsu.push_back(bunsetsu);
        session.candidatePaths.push_back(candidate);

        CandidateItem candidateItem;
        candidateItem.start = 0;
        candidateItem.end = static_cast<LONG>(_rawInput.size());
        candidateItem.startSegmentIndex = 0;
        candidateItem.endSegmentIndex = 0;
        candidateItem.sourceCandidateIndex = 0;
        candidateItem.reading = _rawInput;
        for (const std::wstring& candidateText : segment.candidates)
        {
            candidateItem.displayText = candidateText;
            AppendUniqueCandidateItem(&session.candidateItems, candidateItem);
        }

        session.focusedSegmentIndex = -1;
        _conversionSession = session;
        if(deferred.pending)_deferred=std::move(pending);
        _phase = CompositionPhase::Converting;
        UpdateBoundariesFromSegments();
        RebuildConversionDisplay();
        return true;
    }

    ConversionResult result;
    if (!preferredCandidates.empty())
    {
        result.candidates = preferredCandidates;
    }
    else if (HasLiveConversionPreviewForCurrentReading())
    {
        result.candidates = _liveConversionCandidates;
    }
    else
    {
        KanaKanjiConverter::ConvertOptions convertOptions;
        convertOptions.useZenz = allowAi && !liveConversionEnabled;
        convertOptions.leftContext = leftContext;
        convertOptions.rightContext = rightContext;
        result = kanaKanjiConverter.Convert(_reading, convertOptions);
    }

    kanaKanjiConverter.MergeLayer2Candidates(_reading,result,allowAi);
    const auto utility = allowAi ? kanaKanjiConverter.UtilityCandidates(_reading) : std::vector<std::wstring>{};
    if (!utility.empty()) {
        ConversionCandidate candidate; candidate.reading = _reading; candidate.surface = utility.front();
        BunsetsuConversion b; b.start = 0; b.length = static_cast<int>(_reading.size()); b.reading = _reading; b.surface = utility.front(); b.alternatives = utility; AppendUniqueCandidate(&b.alternatives, _reading); candidate.bunsetsu.push_back(std::move(b));
        result.candidates.insert(result.candidates.begin(), std::move(candidate));
    }
    if (result.candidates.empty())
    {
        if (_reading.empty()) return false;
        ConversionCandidate raw;raw.reading=raw.surface=_reading;BunsetsuConversion b;b.length=static_cast<int>(_reading.size());b.reading=b.surface=_reading;b.alternatives={_reading};raw.bunsetsu.push_back(std::move(b));result.candidates.push_back(std::move(raw));
    }

    const auto supplementary = kanaKanjiConverter.SupplementaryCandidates(_reading);
    if (!supplementary.empty()) {
        for(const auto& surface : supplementary) {
            if(surface.empty() || std::any_of(result.candidates.begin(),result.candidates.end(),[&](const auto& c){return c.surface==surface;})) continue;
            ConversionCandidate c; c.reading=_reading; c.surface=surface;
            BunsetsuConversion b; b.start=0; b.length=static_cast<int>(_reading.size()); b.reading=_reading; b.surface=surface; b.alternatives={surface,_reading}; c.bunsetsu.push_back(std::move(b)); result.candidates.push_back(std::move(c));
        }
    }
    kanaKanjiConverter.FilterBlocked(_reading,result);
    if(result.candidates.empty()) return false;
    if(preferredCandidates.empty() && rightContext.empty()) android_layer2::promoteExactInput(_reading,result);
    if(allowAi) {
        pending.rankSeed=result.candidates;
        kanaKanjiConverter.RerankExplicit(_reading,leftContext,result.candidates,rightContext);
        pending.translationSource=result.candidates.front().surface;
        auto translation=kanaKanjiConverter.TranslateExplicit(pending.translationSource);
        if(!translation.empty() && !kanaKanjiConverter.IsBlockedCandidate(_reading,translation) && std::none_of(result.candidates.begin(),result.candidates.end(),[&](const auto& c){return c.surface==translation;})) {
            ConversionCandidate c;c.reading=_reading;c.surface=translation;BunsetsuConversion b;b.start=0;b.length=static_cast<int>(_reading.size());b.reading=_reading;b.surface=translation;b.alternatives={translation};c.bunsetsu.push_back(std::move(b));result.candidates.push_back(std::move(c));
        }
    }
    if (allowAi)
    {
        auto templates = AndroidUserDictionary::MatchTemplates(_reading);
        auto history=AndroidUserDictionary::SymbolHistory(_reading);
        templates.insert(templates.end(),history.begin(),history.end());
        std::vector<std::wstring> alternatives;
        for (const auto& t : templates)
            if (!kanaKanjiConverter.IsBlockedCandidate(_reading, t.word)) alternatives.push_back(t.word);
        for (auto it = templates.rbegin(); it != templates.rend(); ++it)
        {
            if (FindCandidateIndex(alternatives, it->word) < 0) continue;
            auto& candidates = result.candidates;
            candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                [&](const auto& c) { return c.surface == it->word; }), candidates.end());
            ConversionCandidate c;
            c.reading = _reading;
            c.surface = it->word;
            c.totalCost = it->score;
            BunsetsuConversion b;
            b.length = static_cast<int>(_reading.size());
            b.reading = _reading;
            b.surface = c.surface;
            b.alternatives = alternatives;
            c.bunsetsu.push_back(std::move(b));
            candidates.insert(candidates.begin(), std::move(c));
        }
    }
    kanaKanjiConverter.ApplySavedOrder(_reading,result.candidates);
    session.candidatePaths = result.candidates;

    const ConversionCandidate& candidate = session.candidatePaths[0];

    for (const BunsetsuConversion& bunsetsu : candidate.bunsetsu)
    {
        if (bunsetsu.length <= 0)
        {
            continue;
        }

        Segment segment = BuildSegmentFromBunsetsu(bunsetsu, converter);
        if (segment.start >= segment.end)
        {
            continue;
        }

        session.segments.push_back(segment);
    }

    if (session.segments.empty())
    {
        return false;
    }

    for (size_t pathIndex = 0; pathIndex < session.candidatePaths.size(); ++pathIndex)
    {
        const ConversionCandidate& pathCandidate = session.candidatePaths[pathIndex];
        const std::vector<BunsetsuConversion>& bunsetsu = pathCandidate.bunsetsu;

        for (size_t startIndex = 0; startIndex < bunsetsu.size(); ++startIndex)
        {
            LONG start = static_cast<LONG>(bunsetsu[startIndex].start);
            LONG end = start;

            for (size_t endIndex = startIndex; endIndex < bunsetsu.size(); ++endIndex)
            {
                end = static_cast<LONG>(bunsetsu[endIndex].start + bunsetsu[endIndex].length);
                const int startSegmentIndex = FindSegmentIndexByStart(session.segments, start);
                const int endSegmentIndex = FindSegmentIndexByEnd(session.segments, end);
                if (startSegmentIndex < 0 || endSegmentIndex < 0 || startSegmentIndex > endSegmentIndex)
                {
                    continue;
                }

                CandidateItem candidateItem;
                candidateItem.start = start;
                candidateItem.end = end;
                candidateItem.startSegmentIndex = startSegmentIndex;
                candidateItem.endSegmentIndex = endSegmentIndex;
                candidateItem.sourceCandidateIndex = static_cast<int>(pathIndex);
                candidateItem.reading = _reading.substr(
                    static_cast<size_t>(start),
                    static_cast<size_t>(end - start));
                candidateItem.displayText = JoinSurfaceRange(bunsetsu, startIndex, endIndex + 1);
                if(kanaKanjiConverter.IsBlockedCandidate(candidateItem.reading,candidateItem.displayText)) continue;
                AppendUniqueCandidateItem(&session.candidateItems, candidateItem);

                if (startSegmentIndex == endSegmentIndex)
                {
                    AppendUniqueCandidate(&session.segments[static_cast<size_t>(startSegmentIndex)].candidates, candidateItem.displayText);
                }
            }
        }
    }

    session.focusedSegmentIndex = -1;
    _conversionSession = session;
    if(deferred.pending)_deferred=std::move(pending);
    _phase = CompositionPhase::Converting;
    UpdateBoundariesFromSegments();
    RebuildConversionDisplay();
    return true;
}

bool CompositionState::AppendDeferredCandidate(const KanaKanjiConverter& converter,const std::wstring& surface)
{
    const auto& reading=_deferred.alphabetic?_deferred.raw:_deferred.reading;
    auto& session=_conversionSession;
    if(surface.empty()||surface.size()>4096||surface.find(L'\0')!=std::wstring::npos||converter.IsBlockedCandidate(reading,surface)||session.segments.empty())return false;
    if(session.segments.size()==1){
        auto& seg=session.segments.front();
        if(FindCandidateIndex(seg.candidates,surface)>=0)return false;
        // The UI supports at most 50 candidates. Keep the selected index stable, insert a new
        // AI result into a visible slot when possible, without changing selected text.
        if(seg.candidates.size()>=50){if(seg.selectedCandidateIndex>=49)return false;seg.candidates.insert(seg.candidates.begin()+49,surface);}
        else seg.candidates.push_back(surface);
    }else if(std::any_of(session.candidatePaths.begin(),session.candidatePaths.end(),[&](const auto& p){return p.surface==surface;}))return false;
    ConversionCandidate c;c.reading=reading;c.surface=surface;
    BunsetsuConversion b;b.start=0;b.length=static_cast<int>(reading.size());b.reading=reading;b.surface=surface;b.alternatives={surface};c.bunsetsu.push_back(std::move(b));
    CandidateItem item;item.start=0;item.end=static_cast<LONG>(reading.size());item.startSegmentIndex=0;item.endSegmentIndex=static_cast<int>(session.segments.size())-1;item.sourceCandidateIndex=static_cast<int>(session.candidatePaths.size());item.reading=reading;item.displayText=surface;
    session.candidatePaths.push_back(std::move(c));AppendUniqueCandidateItem(&session.candidateItems,item);
    return true;
}

bool CompositionState::RefreshDeferredCandidates(const KanaKanjiConverter& converter)
{
    if(!_deferred.id)return false;
    if((_phase!=CompositionPhase::Converting&&_phase!=CompositionPhase::CandidateSelecting&&_phase!=CompositionPhase::RechunkSelecting)||_zeroQueryActive||_rawInput!=_deferred.raw||_reading!=_deferred.reading||_alphabeticPreeditActive!=_deferred.alphabetic||std::chrono::steady_clock::now()>=_deferred.deadline||std::any_of(_conversionSession.segments.begin(),_conversionSession.segments.end(),[](const auto& s){return s.isCommitted;})) {CancelDeferredCandidates();return false;}
    DeferredRequestScope poll(_deferred.id,true,_deferred.token);
    bool changed=false;
    // Do not modify currently displayed preedit or segment boundaries. New full-reading
    // paths are available from the existing rechunk picker for multi-segment conversion.
    for(const auto& s:converter.UtilityCandidates(_deferred.alphabetic?_deferred.raw:_deferred.reading))changed=AppendDeferredCandidate(converter,s)||changed;
    if(_deferred.alphabetic)changed=AppendDeferredCandidate(converter,converter.GrammarExplicit(_deferred.raw))||changed;
    if(!_deferred.rankSeed.empty()) {
        auto ranked=_deferred.rankSeed;
        converter.RerankExplicit(_deferred.reading,_deferred.left,ranked,_deferred.right);
        bool orderChanged=ranked.size()!=_deferred.rankSeed.size();for(size_t i=0;i<std::min(ranked.size(),_deferred.rankSeed.size());++i)if(ranked[i].surface!=_deferred.rankSeed[i].surface){orderChanged=true;break;}
        if(orderChanged&&_phase!=CompositionPhase::RechunkSelecting){
            for(auto& seg:_conversionSession.segments){
                std::vector<std::wstring> names;
                if(_conversionSession.segments.size()==1){for(const auto& c:ranked)names.push_back(c.surface);}
                else names=DeferredSegmentOrder(ranked,seg.start,seg.end);
                changed=ReorderDeferredAlternatives(seg.candidates,seg.selectedCandidateIndex,names)||changed;
            }
        }
    }
    if(!_deferred.translationSource.empty())changed=AppendDeferredCandidate(converter,converter.TranslateExplicit(_deferred.translationSource))||changed;
    if(!poll.pending)CancelDeferredCandidates();
    return changed&&_phase==CompositionPhase::CandidateSelecting;
}

bool CompositionState::BeginZeroQuery(const std::vector<std::wstring>& candidates)
{
    if (_phase != CompositionPhase::Idle || candidates.empty()) return false;
    Reset();
    Segment segment;
    segment.candidates = candidates;
    segment.selectedCandidateIndex = 0;
    segment.currentDisplayText = candidates.front();
    _conversionSession.segments.push_back(std::move(segment));
    _conversionSession.focusedSegmentIndex = 0;
    _phase = CompositionPhase::CandidateSelecting;
    _zeroQueryActive = true;
    RebuildConversionDisplay();
    return true;
}

void CompositionState::FinishZeroQuery()
{
    if (_zeroQueryActive) {
        // Keep the committed composition range when EndComposition is called.
        _rawInput = L" ";
        _zeroQueryActive = false;
    }
}

void CompositionState::EnterCandidateSelecting()
{
    if (HasFocusedSegment())
    {
        _phase = CompositionPhase::CandidateSelecting;
    }
}

bool CompositionState::BeginSegmentSelection()
{
    const int focusIndex = FindFirstUncommittedSegment();
    if (focusIndex < 0)
    {
        return false;
    }

    _conversionSession.focusedSegmentIndex = focusIndex;
    _phase = CompositionPhase::CandidateSelecting;
    RebuildConversionDisplay();
    return true;
}

bool CompositionState::BeginRechunkSelection(const RomajiKanaConverter& converter)
{
    if (_zeroQueryActive) return false;
    if (!HasFocusedSegment())
    {
        return false;
    }

    const std::vector<RechunkOption> options = BuildRechunkOptionsForFocusedSegment(converter);
    if (options.empty())
    {
        return false;
    }

    _conversionSession.rechunkOptions = options;
    _conversionSession.rechunkLabels.clear();
    _conversionSession.rechunkLabels.reserve(options.size());
    for (const RechunkOption& option : options)
    {
        _conversionSession.rechunkLabels.push_back(option.label);
    }

    _phase = CompositionPhase::RechunkSelecting;
    UpdateRechunkSelection(0);
    RebuildConversionDisplay();
    return true;
}

bool CompositionState::AdjustFocusedSegmentBoundary(bool adjustLeft, const RomajiKanaConverter& converter)
{
    if (_zeroQueryActive) return false;
    const Segment* focusedSegment = GetFocusedSegment();
    if (focusedSegment == nullptr)
    {
        return false;
    }

    const LONG currentStart = focusedSegment->start;
    const LONG currentEnd = focusedSegment->end;
    const std::vector<RechunkOption> options = BuildRechunkOptionsForFocusedSegment(converter);

    const RechunkOption* bestOption = nullptr;
    int bestReplacementIndex = -1;
    LONG bestDelta = 0;

    for (const RechunkOption& option : options)
    {
        for (size_t replacementIndex = 0; replacementIndex < option.replacementSegments.size(); ++replacementIndex)
        {
            const Segment& replacement = option.replacementSegments[replacementIndex];
            LONG delta = 0;
            if (adjustLeft)
            {
                if (replacement.end != currentEnd || replacement.start >= currentStart)
                {
                    continue;
                }

                delta = currentStart - replacement.start;
            }
            else
            {
                if (replacement.start != currentStart || replacement.end <= currentEnd)
                {
                    continue;
                }

                delta = replacement.end - currentEnd;
            }

            if (bestOption == nullptr || delta < bestDelta)
            {
                bestOption = &option;
                bestReplacementIndex = static_cast<int>(replacementIndex);
                bestDelta = delta;
            }
        }
    }

    if (bestOption == nullptr || bestReplacementIndex < 0)
    {
        return false;
    }

    return ApplyRechunkOption(*bestOption, bestReplacementIndex);
}

bool CompositionState::SelectNextCandidate()
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        if (_conversionSession.rechunkOptions.empty())
        {
            return false;
        }

        int nextIndex = _conversionSession.selectedRechunkOptionIndex + 1;
        if (nextIndex >= static_cast<int>(_conversionSession.rechunkOptions.size()))
        {
            nextIndex = 0;
        }

        UpdateRechunkSelection(nextIndex);
        RebuildConversionDisplay();
        return true;
    }

    Segment* segment = GetFocusedSegment();
    if (segment == nullptr || segment->candidates.empty())
    {
        return false;
    }

    int nextIndex = segment->selectedCandidateIndex + 1;
    if (nextIndex >= static_cast<int>(segment->candidates.size()))
    {
        nextIndex = 0;
    }

    UpdateSegmentSelection(*segment, nextIndex);
    _phase = CompositionPhase::CandidateSelecting;
    RebuildConversionDisplay();
    return true;
}

bool CompositionState::SelectPrevCandidate()
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        if (_conversionSession.rechunkOptions.empty())
        {
            return false;
        }

        int nextIndex = _conversionSession.selectedRechunkOptionIndex - 1;
        if (nextIndex < 0)
        {
            nextIndex = static_cast<int>(_conversionSession.rechunkOptions.size()) - 1;
        }

        UpdateRechunkSelection(nextIndex);
        RebuildConversionDisplay();
        return true;
    }

    Segment* segment = GetFocusedSegment();
    if (segment == nullptr || segment->candidates.empty())
    {
        return false;
    }

    int nextIndex = segment->selectedCandidateIndex - 1;
    if (nextIndex < 0)
    {
        nextIndex = static_cast<int>(segment->candidates.size()) - 1;
    }

    UpdateSegmentSelection(*segment, nextIndex);
    _phase = CompositionPhase::CandidateSelecting;
    RebuildConversionDisplay();
    return true;
}

bool CompositionState::SelectFirstCandidate()
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        if (_conversionSession.rechunkOptions.empty())
        {
            return false;
        }

        UpdateRechunkSelection(0);
        RebuildConversionDisplay();
        return true;
    }

    Segment* segment = GetFocusedSegment();
    if (segment == nullptr || segment->candidates.empty())
    {
        return false;
    }

    UpdateSegmentSelection(*segment, 0);
    _phase = CompositionPhase::CandidateSelecting;
    RebuildConversionDisplay();
    return true;
}

bool CompositionState::SelectLastCandidate()
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        if (_conversionSession.rechunkOptions.empty())
        {
            return false;
        }

        UpdateRechunkSelection(static_cast<int>(_conversionSession.rechunkOptions.size()) - 1);
        RebuildConversionDisplay();
        return true;
    }

    Segment* segment = GetFocusedSegment();
    if (segment == nullptr || segment->candidates.empty())
    {
        return false;
    }

    UpdateSegmentSelection(*segment, static_cast<int>(segment->candidates.size()) - 1);
    _phase = CompositionPhase::CandidateSelecting;
    RebuildConversionDisplay();
    return true;
}

bool CompositionState::SelectCandidatePage(int delta, int pageSize)
{
    if (pageSize <= 0 || !HasCandidates())
    {
        return false;
    }

    const int candidateCount = static_cast<int>(GetCandidates().size());
    if (candidateCount <= 0)
    {
        return false;
    }

    int selectedIndex = GetSelectedCandidateIndex();
    if (selectedIndex < 0 || selectedIndex >= candidateCount)
    {
        selectedIndex = 0;
    }

    const int pageCount = (candidateCount + pageSize - 1) / pageSize;
    const int rowIndex = selectedIndex % pageSize;
    int pageIndex = selectedIndex / pageSize;
    pageIndex += delta;
    while (pageIndex < 0)
    {
        pageIndex += pageCount;
    }
    while (pageIndex >= pageCount)
    {
        pageIndex -= pageCount;
    }

    int targetIndex = pageIndex * pageSize + rowIndex;
    if (targetIndex >= candidateCount)
    {
        targetIndex = candidateCount - 1;
    }

    SetSelectedCandidateIndex(targetIndex);
    return true;
}

bool CompositionState::MoveFocusLeft()
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        return SelectPrevCandidate();
    }

    if (!HasFocusedSegment())
    {
        return false;
    }

    const int previousFocus = FindPrevUncommittedSegment(_conversionSession.focusedSegmentIndex - 1);
    if (previousFocus < 0)
    {
        return false;
    }

    _conversionSession.focusedSegmentIndex = previousFocus;
    if (_phase == CompositionPhase::Converting || _phase == CompositionPhase::CandidateSelecting)
    {
        RebuildConversionDisplay();
    }
    return true;
}

bool CompositionState::MoveFocusRight()
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        return SelectNextCandidate();
    }

    if (!HasFocusedSegment())
    {
        return false;
    }

    const int nextFocus = FindNextUncommittedSegment(_conversionSession.focusedSegmentIndex + 1);
    if (nextFocus < 0)
    {
        return false;
    }

    _conversionSession.focusedSegmentIndex = nextFocus;
    if (_phase == CompositionPhase::Converting || _phase == CompositionPhase::CandidateSelecting)
    {
        RebuildConversionDisplay();
    }
    return true;
}

bool CompositionState::CommitFocusedSegment()
{
    Segment* segment = GetFocusedSegment();
    if (segment == nullptr)
    {
        return false;
    }

    segment->isCommitted = true;

    const int nextFocus = FindNextUncommittedSegment(_conversionSession.focusedSegmentIndex + 1);
    if (nextFocus >= 0)
    {
        _conversionSession.focusedSegmentIndex = nextFocus;
        _phase = CompositionPhase::CandidateSelecting;
    }
    else
    {
        _conversionSession.focusedSegmentIndex = -1;
        _phase = CompositionPhase::Converting;
    }

    RebuildConversionDisplay();
    return true;
}

bool CompositionState::ApplySelectedRechunkOption()
{
    RechunkOption* option = GetSelectedRechunkOption();
    if (option == nullptr)
    {
        return false;
    }

    return ApplyRechunkOption(*option, 0);
}

bool CompositionState::ApplyRechunkOption(const RechunkOption& option, int focusedReplacementIndex)
{
    if (option.replaceSegmentStart < 0 ||
        option.replaceSegmentEnd < option.replaceSegmentStart ||
        option.replaceSegmentEnd >= static_cast<int>(_conversionSession.segments.size()))
    {
        return false;
    }

    if (focusedReplacementIndex < 0 ||
        focusedReplacementIndex >= static_cast<int>(option.replacementSegments.size()))
    {
        focusedReplacementIndex = 0;
    }

    std::vector<Segment>& segments = _conversionSession.segments;
    const std::vector<Segment>::iterator eraseBegin = segments.begin() + option.replaceSegmentStart;
    const std::vector<Segment>::iterator eraseEnd = segments.begin() + option.replaceSegmentEnd + 1;
    segments.erase(eraseBegin, eraseEnd);
    segments.insert(
        segments.begin() + option.replaceSegmentStart,
        option.replacementSegments.begin(),
        option.replacementSegments.end());

    _conversionSession.focusedSegmentIndex = option.replaceSegmentStart + focusedReplacementIndex;
    _conversionSession.rechunkOptions.clear();
    _conversionSession.rechunkLabels.clear();
    _conversionSession.selectedRechunkOptionIndex = -1;
    _phase = CompositionPhase::CandidateSelecting;
    UpdateBoundariesFromSegments();
    RebuildConversionDisplay();
    return true;
}

bool CompositionState::CancelRechunkSelection()
{
    if (_phase != CompositionPhase::RechunkSelecting)
    {
        return false;
    }

    _conversionSession.rechunkOptions.clear();
    _conversionSession.rechunkLabels.clear();
    _conversionSession.selectedRechunkOptionIndex = -1;
    _phase = CompositionPhase::CandidateSelecting;
    RebuildConversionDisplay();
    return true;
}

bool CompositionState::HasFocusedSegment() const
{
    return GetFocusedSegment() != nullptr;
}

bool CompositionState::HasUncommittedSegments() const
{
    for (const Segment& segment : _conversionSession.segments)
    {
        if (!segment.isCommitted)
        {
            return true;
        }
    }

    return false;
}

bool CompositionState::HasSelectedCandidate() const
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        return !_conversionSession.rechunkOptions.empty();
    }

    return !_conversionSession.segments.empty();
}

const std::wstring& CompositionState::GetSelectedCandidate() const
{
    const RechunkOption* option = GetSelectedRechunkOption();
    if (option != nullptr)
    {
        return option->label;
    }

    const Segment* segment = GetFocusedSegment();
    if (segment != nullptr)
    {
        return segment->currentDisplayText;
    }

    return _preedit;
}

void CompositionState::CancelConversion(InputMode mode, const RomajiKanaConverter& converter)
{
    if (_zeroQueryActive) { Reset(); return; }
    if (!_conversionSession.segments.empty())
    {
        _caretPosition = _conversionSession.originalCaretPosition;
    }

    ResetConversionSession();
    _phase = _rawInput.empty() ? CompositionPhase::Idle : CompositionPhase::Composing;
    RebuildTexts(mode, converter);
}

std::vector<CompositionState::DisplaySpan> CompositionState::GetDisplaySpans() const
{
    std::vector<DisplaySpan> spans;
    LONG cursor = 0;

    for (size_t i = 0; i < _conversionSession.segments.size(); ++i)
    {
        const Segment& segment = _conversionSession.segments[i];
        DisplaySpan span;
        span.start = cursor;
        cursor += static_cast<LONG>(segment.currentDisplayText.size());
        span.end = cursor;
        span.focused = (static_cast<int>(i) == _conversionSession.focusedSegmentIndex);
        spans.push_back(span);
    }

    return spans;
}

std::wstring CompositionState::GetHiraganaText(const RomajiKanaConverter& converter) const
{
    return BuildPreeditText(_rawInput, InputMode::Hiragana, converter);
}

std::wstring CompositionState::GetKatakanaText(const RomajiKanaConverter& converter) const
{
    return BuildPreeditText(_rawInput, InputMode::FullwidthKatakana, converter);
}

std::wstring CompositionState::GetHalfwidthRomanText() const
{
    return _rawInput;
}

std::wstring CompositionState::GetFullwidthRomanText() const
{
    return ToFullwidth(_rawInput);
}

int CompositionState::GetSelectedCandidateIndex() const
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        return _conversionSession.selectedRechunkOptionIndex;
    }

    const Segment* segment = GetFocusedSegment();
    return (segment != nullptr) ? segment->selectedCandidateIndex : -1;
}

void CompositionState::SetSelectedCandidateIndex(int index)
{
    if (_phase == CompositionPhase::RechunkSelecting)
    {
        UpdateRechunkSelection(index);
        RebuildConversionDisplay();
        return;
    }

    Segment* segment = GetFocusedSegment();
    if (segment == nullptr)
    {
        return;
    }

    UpdateSegmentSelection(*segment, index);
    RebuildConversionDisplay();
}

void CompositionState::RebuildTexts(InputMode mode, const RomajiKanaConverter& converter)
{
    _reading = converter.ConvertFromRaw(_rawInput);
    _preedit = BuildPreeditText(_rawInput, mode, converter);
    ClearLiveConversionPreview();

    SyncCaretFromRawCursor(mode, converter);
    _preeditCursor = _caretPosition;
    RebuildBoundaries();
    SyncLegacyBuffer();
}

void CompositionState::RebuildBoundaries()
{
    _boundaries = BuildDefaultBoundaries(_reading);
}

void CompositionState::RebuildConversionDisplay()
{
    std::wstring converted;
    LONG focusCursor = -1;
    ClearLiveConversionPreview();

    for (size_t i = 0; i < _conversionSession.segments.size(); ++i)
    {
        converted += _conversionSession.segments[i].currentDisplayText;
        if (static_cast<int>(i) == _conversionSession.focusedSegmentIndex)
        {
            focusCursor = static_cast<LONG>(converted.size());
        }
    }

    if (focusCursor < 0)
    {
        focusCursor = static_cast<LONG>(converted.size());
    }

    _preedit = converted;
    _preeditCursor = focusCursor;
    SyncLegacyBuffer();
}

void CompositionState::ResetConversionSession()
{
    CancelDeferredCandidates();
    _conversionSession.segments.clear();
    _conversionSession.candidatePaths.clear();
    _conversionSession.candidateItems.clear();
    _conversionSession.rechunkOptions.clear();
    _conversionSession.rechunkLabels.clear();
    _conversionSession.selectedRechunkOptionIndex = -1;
    _conversionSession.focusedSegmentIndex = -1;
    _conversionSession.originalCaretPosition = 0;
}

void CompositionState::SyncRawCursorFromCaret(InputMode mode, const RomajiKanaConverter& converter)
{
    const LONG visibleLength = static_cast<LONG>(BuildPreeditText(_rawInput, mode, converter).size());
    if (_caretPosition < 0)
    {
        _caretPosition = 0;
    }
    if (_caretPosition > visibleLength)
    {
        _caretPosition = visibleLength;
    }

    _rawCursor = RawCursorFromVisibleCursor(_rawInput, _caretPosition, mode, converter);
}

void CompositionState::SyncCaretFromRawCursor(InputMode mode, const RomajiKanaConverter& converter)
{
    if (_rawCursor < 0)
    {
        _rawCursor = 0;
    }
    if (_rawCursor > static_cast<LONG>(_rawInput.size()))
    {
        _rawCursor = static_cast<LONG>(_rawInput.size());
    }

    const std::wstring visiblePrefix = BuildPreeditText(_rawInput.substr(0, _rawCursor), mode, converter);
    _caretPosition = static_cast<LONG>(visiblePrefix.size());
}

LONG CompositionState::GetReadingCursor(const RomajiKanaConverter& converter) const
{
    const std::wstring readingPrefix = converter.ConvertFromRaw(_rawInput.substr(0, _rawCursor));
    return static_cast<LONG>(readingPrefix.size());
}

int CompositionState::FindPrevUncommittedSegment(int startIndex) const
{
    for (int index = startIndex; index >= 0; --index)
    {
        if (!_conversionSession.segments[index].isCommitted)
        {
            return index;
        }
    }

    return -1;
}

int CompositionState::FindFirstUncommittedSegment() const
{
    return FindNextUncommittedSegment(0);
}

int CompositionState::FindNextUncommittedSegment(int startIndex) const
{
    for (int index = startIndex; index < static_cast<int>(_conversionSession.segments.size()); ++index)
    {
        if (!_conversionSession.segments[index].isCommitted)
        {
            return index;
        }
    }

    return -1;
}

CompositionState::Segment* CompositionState::GetFocusedSegment()
{
    if (_conversionSession.focusedSegmentIndex < 0 ||
        _conversionSession.focusedSegmentIndex >= static_cast<int>(_conversionSession.segments.size()))
    {
        return nullptr;
    }

    return &_conversionSession.segments[_conversionSession.focusedSegmentIndex];
}

const CompositionState::Segment* CompositionState::GetFocusedSegment() const
{
    if (_conversionSession.focusedSegmentIndex < 0 ||
        _conversionSession.focusedSegmentIndex >= static_cast<int>(_conversionSession.segments.size()))
    {
        return nullptr;
    }

    return &_conversionSession.segments[_conversionSession.focusedSegmentIndex];
}

CompositionState::RechunkOption* CompositionState::GetSelectedRechunkOption()
{
    if (_conversionSession.selectedRechunkOptionIndex < 0 ||
        _conversionSession.selectedRechunkOptionIndex >= static_cast<int>(_conversionSession.rechunkOptions.size()))
    {
        return nullptr;
    }

    return &_conversionSession.rechunkOptions[_conversionSession.selectedRechunkOptionIndex];
}

const CompositionState::RechunkOption* CompositionState::GetSelectedRechunkOption() const
{
    if (_conversionSession.selectedRechunkOptionIndex < 0 ||
        _conversionSession.selectedRechunkOptionIndex >= static_cast<int>(_conversionSession.rechunkOptions.size()))
    {
        return nullptr;
    }

    return &_conversionSession.rechunkOptions[_conversionSession.selectedRechunkOptionIndex];
}

void CompositionState::UpdateSegmentSelection(Segment& segment, int index)
{
    if (segment.candidates.empty())
    {
        segment.selectedCandidateIndex = -1;
        segment.currentDisplayText = segment.rawText;
        return;
    }

    if (index < 0)
    {
        index = 0;
    }
    if (index >= static_cast<int>(segment.candidates.size()))
    {
        index = static_cast<int>(segment.candidates.size()) - 1;
    }

    segment.selectedCandidateIndex = index;
    segment.currentDisplayText = segment.candidates[index];
}

void CompositionState::UpdateRechunkSelection(int index)
{
    if (_conversionSession.rechunkOptions.empty())
    {
        _conversionSession.selectedRechunkOptionIndex = -1;
        return;
    }

    if (index < 0)
    {
        index = 0;
    }
    if (index >= static_cast<int>(_conversionSession.rechunkOptions.size()))
    {
        index = static_cast<int>(_conversionSession.rechunkOptions.size()) - 1;
    }

    _conversionSession.selectedRechunkOptionIndex = index;
}

void CompositionState::UpdateBoundariesFromSegments()
{
    _boundaries.clear();
    for (size_t index = 0; index + 1 < _conversionSession.segments.size(); ++index)
    {
        _boundaries.push_back(_conversionSession.segments[index].end);
    }
}

std::vector<CompositionState::RechunkOption> CompositionState::BuildRechunkOptionsForFocusedSegment(
    const RomajiKanaConverter& converter) const
{
    std::vector<RechunkOption> options;
    if (!HasFocusedSegment())
    {
        return options;
    }

    const int focusedIndex = _conversionSession.focusedSegmentIndex;
    const int segmentCount = static_cast<int>(_conversionSession.segments.size());
    for (int spanLength = 1; spanLength <= segmentCount; ++spanLength)
    {
        for (int startIndex = 0; startIndex + spanLength <= segmentCount; ++startIndex)
        {
            const int endIndex = startIndex + spanLength - 1;
            if (focusedIndex < startIndex || focusedIndex > endIndex)
            {
                continue;
            }

            bool containsCommitted = false;
            for (int index = startIndex; index <= endIndex; ++index)
            {
                if (_conversionSession.segments[index].isCommitted)
                {
                    containsCommitted = true;
                    break;
                }
            }
            if (containsCommitted)
            {
                continue;
            }

            const LONG readingStart = _conversionSession.segments[startIndex].start;
            const LONG readingEnd = _conversionSession.segments[endIndex].end;
            for (size_t candidateIndex = 0; candidateIndex < _conversionSession.candidatePaths.size(); ++candidateIndex)
            {
                const std::vector<BunsetsuConversion>& bunsetsu =
                    _conversionSession.candidatePaths[candidateIndex].bunsetsu;
                if (bunsetsu.empty())
                {
                    continue;
                }

                size_t matchStart = 0;
                while (matchStart < bunsetsu.size() &&
                    static_cast<LONG>(bunsetsu[matchStart].start) != readingStart)
                {
                    ++matchStart;
                }
                if (matchStart >= bunsetsu.size())
                {
                    continue;
                }

                LONG coveredEnd = readingStart;
                size_t matchEnd = matchStart;
                while (matchEnd < bunsetsu.size() && coveredEnd < readingEnd)
                {
                    coveredEnd = static_cast<LONG>(bunsetsu[matchEnd].start + bunsetsu[matchEnd].length);
                    ++matchEnd;
                }
                if (coveredEnd != readingEnd)
                {
                    continue;
                }

                std::vector<Segment> replacementSegments;
                replacementSegments.reserve(matchEnd - matchStart);
                for (size_t bunsetsuIndex = matchStart; bunsetsuIndex < matchEnd; ++bunsetsuIndex)
                {
                    Segment replacement = BuildSegmentFromBunsetsu(bunsetsu[bunsetsuIndex], converter);
                    replacement.isCommitted = false;
                    replacementSegments.push_back(replacement);
                }

                if (!HasDifferentSegmentation(
                    _conversionSession.segments,
                    startIndex,
                    endIndex,
                    replacementSegments))
                {
                    continue;
                }

                RechunkOption option;
                option.readingStart = readingStart;
                option.readingEnd = readingEnd;
                option.replaceSegmentStart = startIndex;
                option.replaceSegmentEnd = endIndex;
                option.sourceCandidateIndex = static_cast<int>(candidateIndex);
                option.reading = _reading.substr(
                    static_cast<size_t>(readingStart),
                    static_cast<size_t>(readingEnd - readingStart));
                option.label = BuildRechunkLabel(replacementSegments);
                option.surfaceText = JoinSurfaceRange(bunsetsu, matchStart, matchEnd);
                option.replacementSegments = replacementSegments;

                bool duplicated = false;
                for (const RechunkOption& existing : options)
                {
                    if (existing.replaceSegmentStart == option.replaceSegmentStart &&
                        existing.replaceSegmentEnd == option.replaceSegmentEnd &&
                        existing.label == option.label)
                    {
                        duplicated = true;
                        break;
                    }
                }

                if (!duplicated)
                {
                    options.push_back(option);
                }
            }
        }

        if (!options.empty())
        {
            break;
        }
    }

    return options;
}

CompositionState::Segment CompositionState::BuildSegmentFromBunsetsu(
    const BunsetsuConversion& bunsetsu,
    const RomajiKanaConverter& converter) const
{
    Segment segment;
    segment.start = static_cast<LONG>(bunsetsu.start);
    segment.end = static_cast<LONG>(bunsetsu.start + bunsetsu.length);
    segment.rawText = bunsetsu.reading;

    if (segment.start < 0 || segment.end > static_cast<LONG>(_reading.size()) || segment.start >= segment.end)
    {
        return segment;
    }

    const LONG rawStart = RawCursorFromVisibleCursor(_rawInput, segment.start, InputMode::Hiragana, converter);
    const LONG rawEnd = RawCursorFromVisibleCursor(_rawInput, segment.end, InputMode::Hiragana, converter);
    const std::wstring rawSegment = _rawInput.substr(rawStart, rawEnd - rawStart);

    segment.candidates = bunsetsu.alternatives;
    AppendUniqueCandidate(&segment.candidates, bunsetsu.surface);
    AppendUniqueCandidate(&segment.candidates, segment.rawText);
    AppendUniqueCandidate(&segment.candidates, BuildPreeditText(rawSegment, InputMode::FullwidthKatakana, converter));
    AppendUniqueCandidate(&segment.candidates, rawSegment);
    AppendUniqueCandidate(&segment.candidates, ToFullwidth(rawSegment));

    if (!segment.candidates.empty())
    {
        int selectedIndex = FindCandidateIndex(segment.candidates, bunsetsu.surface);
        if (selectedIndex < 0)
        {
            selectedIndex = 0;
        }

        segment.selectedCandidateIndex = selectedIndex;
        segment.currentDisplayText = segment.candidates[selectedIndex];
    }
    else
    {
        segment.selectedCandidateIndex = -1;
        segment.currentDisplayText = bunsetsu.surface;
    }

    return segment;
}

void CompositionState::SyncLegacyBuffer()
{
    _legacyBuffer.SetRaw(_rawInput, _rawCursor);
    _legacyBuffer.SetSurface(_preedit, _preeditCursor);
    _legacyBuffer.EnableLiveConversion(!_liveConversionText.empty());
    if (_liveConversionText.empty())
    {
        _legacyBuffer.ClearLiveConversionText();
    }
    else
    {
        _legacyBuffer.SetLiveConversionText(_liveConversionText);
    }
}

void CompositionState::ClearLiveConversionPreview()
{
    _liveConversionText.clear();
    _liveConversionCursor = 0;
    _liveConversionCandidates.clear();
    _liveConversionReadingCache.clear();
}

std::wstring CompositionState::BuildPreeditText(const std::wstring& raw, InputMode mode, const RomajiKanaConverter& converter)
{
    switch (mode)
    {
    case InputMode::FullwidthKatakana:
        return HiraganaToFullwidthKatakana(converter.ConvertFromRaw(raw));
    case InputMode::HalfwidthKatakana:
        return HiraganaToHalfwidthKatakana(converter.ConvertFromRaw(raw));
    case InputMode::FullwidthAlphanumeric:
        return ToFullwidth(raw);
    case InputMode::DirectInput:
        return raw;
    case InputMode::Hiragana:
    default:
        return converter.ConvertFromRaw(raw);
    }
}

LONG CompositionState::RawCursorFromVisibleCursor(const std::wstring& raw, LONG visibleCursor, InputMode mode, const RomajiKanaConverter& converter)
{
    if (visibleCursor <= 0)
    {
        return 0;
    }

    if (mode == InputMode::Hiragana ||
        mode == InputMode::HalfwidthKatakana ||
        mode == InputMode::FullwidthKatakana)
    {
        const std::vector<RomajiKanaConverter::ConversionSpan> spans = converter.BuildConversionSpans(raw);
        LONG visibleOffset = 0;
        LONG bestRaw = 0;

        for (const RomajiKanaConverter::ConversionSpan& span : spans)
        {
            std::wstring visibleText = span.text;
            switch (mode)
            {
            case InputMode::FullwidthKatakana:
                visibleText = HiraganaToFullwidthKatakana(span.text);
                break;
            case InputMode::HalfwidthKatakana:
                visibleText = HiraganaToHalfwidthKatakana(span.text);
                break;
            case InputMode::Hiragana:
            default:
                break;
            }

            const LONG spanVisibleLength = static_cast<LONG>(visibleText.size());
            if (visibleCursor >= visibleOffset + spanVisibleLength)
            {
                visibleOffset += spanVisibleLength;
                bestRaw = static_cast<LONG>(span.rawEnd);
                continue;
            }

            if (visibleCursor <= visibleOffset)
            {
                return bestRaw;
            }

            const size_t rawSpanLength = span.rawEnd - span.rawStart;
            if (rawSpanLength <= 1)
            {
                return static_cast<LONG>(span.rawStart);
            }

            const LONG targetWithinSpan = visibleCursor - visibleOffset;
            LONG resolvedRaw = static_cast<LONG>(span.rawStart);
            const std::wstring rawSpan = raw.substr(span.rawStart, rawSpanLength);
            for (size_t rawOffset = 1; rawOffset <= rawSpanLength; ++rawOffset)
            {
                const LONG partialVisibleLength = static_cast<LONG>(
                    BuildPreeditText(rawSpan.substr(0, rawOffset), mode, converter).size());
                if (partialVisibleLength > targetWithinSpan)
                {
                    break;
                }

                resolvedRaw = static_cast<LONG>(span.rawStart + rawOffset);
                if (partialVisibleLength == targetWithinSpan)
                {
                    return resolvedRaw;
                }
            }

            return resolvedRaw;
        }

        return bestRaw;
    }

    LONG bestRaw = 0;
    const LONG rawLength = static_cast<LONG>(raw.size());
    for (LONG rawCursor = 0; rawCursor <= rawLength; ++rawCursor)
    {
        const std::wstring visiblePrefix = BuildPreeditText(raw.substr(0, rawCursor), mode, converter);
        const LONG currentVisibleCursor = static_cast<LONG>(visiblePrefix.size());
        if (currentVisibleCursor <= visibleCursor)
        {
            bestRaw = rawCursor;
            continue;
        }

        break;
    }

    return bestRaw;
}

std::vector<LONG> CompositionState::NormalizeBoundaries(const std::wstring& text, const std::vector<LONG>& boundaries)
{
    std::vector<LONG> result = boundaries;
    const LONG textLength = static_cast<LONG>(text.size());

    result.erase(
        std::remove_if(
            result.begin(),
            result.end(),
            [textLength](LONG boundary)
            {
                return boundary <= 0 || boundary >= textLength;
            }),
        result.end());

    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    result.push_back(textLength);
    return result;
}

std::vector<LONG> CompositionState::BuildDefaultBoundaries(const std::wstring& text)
{
    std::vector<LONG> boundaries;
    const LONG textLength = static_cast<LONG>(text.size());
    LONG segmentStart = 0;

    for (LONG index = 0; index < textLength; ++index)
    {
        if (!IsParticleBoundaryCandidate(text[index]))
        {
            continue;
        }

        if (index > segmentStart)
        {
            boundaries.push_back(index);
        }

        boundaries.push_back(index + 1);
        segmentStart = index + 1;
    }

    return NormalizeBoundaries(text, boundaries);
}

bool CompositionState::IsParticleBoundaryCandidate(WCHAR ch)
{
    switch (ch)
    {
    case 0x306F:
    case 0x304C:
    case 0x3092:
    case 0x306B:
    case 0x3067:
    case 0x3068:
    case 0x3078:
    case 0x3082:
    case 0x3084:
    case 0x306E:
    case 0x306D:
    case 0x3088:
    case 0x304B:
    case 0x306A:
    case 0x3001:
    case 0x3002:
        return true;
    default:
        return false;
    }
}

std::wstring CompositionState::ToFullwidth(const std::wstring& src)
{
    if (src.empty())
    {
        return L"";
    }

    int required = LCMapStringW(
        LOCALE_INVARIANT,
        LCMAP_FULLWIDTH,
        src.c_str(),
        static_cast<int>(src.size()),
        NULL,
        0);

    if (required <= 0)
    {
        return src;
    }

    std::wstring result(required, L'\0');
    LCMapStringW(
        LOCALE_INVARIANT,
        LCMAP_FULLWIDTH,
        src.c_str(),
        static_cast<int>(src.size()),
        &result[0],
        required);
    return result;
}

std::wstring CompositionState::HiraganaToFullwidthKatakana(const std::wstring& src)
{
    if (src.empty())
    {
        return L"";
    }

    int required = LCMapStringW(
        LOCALE_INVARIANT,
        LCMAP_KATAKANA,
        src.c_str(),
        static_cast<int>(src.size()),
        NULL,
        0);

    if (required <= 0)
    {
        return src;
    }

    std::wstring result(required, L'\0');
    LCMapStringW(
        LOCALE_INVARIANT,
        LCMAP_KATAKANA,
        src.c_str(),
        static_cast<int>(src.size()),
        &result[0],
        required);
    return result;
}

std::wstring CompositionState::HiraganaToHalfwidthKatakana(const std::wstring& src)
{
    std::wstring katakana = HiraganaToFullwidthKatakana(src);
    if (katakana.empty())
    {
        return katakana;
    }

    int required = LCMapStringW(
        LOCALE_INVARIANT,
        LCMAP_HALFWIDTH,
        katakana.c_str(),
        static_cast<int>(katakana.size()),
        NULL,
        0);

    if (required <= 0)
    {
        return katakana;
    }

    std::wstring result(required, L'\0');
    LCMapStringW(
        LOCALE_INVARIANT,
        LCMAP_HALFWIDTH,
        katakana.c_str(),
        static_cast<int>(katakana.size()),
        &result[0],
        required);
    return result;
}
