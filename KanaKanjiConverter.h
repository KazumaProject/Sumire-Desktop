#pragma once

#include <memory>
#include <filesystem>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ConversionTypes.h"
#include "AndroidEnglishGrammar.h"

class ILexicon;
class LexiconRegistry;
class ZenzClient;
class AndroidEngine;
class AndroidLearning;
class AndroidExtras;

class KanaKanjiConverter
{
public:
    struct ConvertOptions
    {
        bool useZenz = true;
        bool zenzOnly = false;
        std::wstring leftContext;
        std::wstring rightContext;
    };

    KanaKanjiConverter();

    void AddLexicon(const std::shared_ptr<ILexicon>& lexicon);
    ConversionResult Convert(const std::wstring& reading) const;
    ConversionResult Convert(const std::wstring& reading, const ConvertOptions& options) const;
    ConversionResult Convert(
        const std::wstring& reading,
        const std::function<bool()>& shouldCancel) const;
    ConversionResult Convert(
        const std::wstring& reading,
        const std::function<bool()>& shouldCancel,
        const ConvertOptions& options) const;
    void RejectLearned(const std::wstring& reading,const std::wstring& skipped,const std::wstring& context);
    void RememberCommit(const std::wstring& reading,const std::wstring& surface,bool explicitChoice,const std::wstring& leftContext,int baseCost=4500,bool phrase=false,int pathLeft=-1,int pathRight=-1,const std::vector<LearningSegment>& segments={});
    void ResetLearningContext();
    bool TrackingCommit() const;
    void ObserveEdit(const std::wstring& context);
    void ClearSessionCache() const;
    void MergeLayer2Candidates(const std::wstring& reading,ConversionResult&,bool allowAi=true) const;
    std::vector<std::wstring> SupplementaryCandidates(const std::wstring& reading) const;
    std::vector<std::wstring> EnglishCandidates(const std::wstring& reading) const;
    std::vector<std::wstring> ZeroQueryCandidates(const std::wstring& context) const;
    std::vector<std::wstring> UtilityCandidates(const std::wstring& reading) const;
    void ApplySavedOrder(const std::wstring& reading,std::vector<ConversionCandidate>& candidates) const;
    void RerankExplicit(const std::wstring& reading,const std::wstring& context,std::vector<ConversionCandidate>&,const std::wstring& rightContext={}) const;
    std::wstring TranslateExplicit(const std::wstring&) const;
    std::wstring GrammarExplicit(const std::wstring&) const;
    std::optional<AndroidGrammarCorrection> GrammarRule(const std::wstring&,bool startsAtDocument) const;
    bool IsBlockedCandidate(const std::wstring& reading,const std::wstring& surface) const;
    void FilterBlocked(const std::wstring& reading, ConversionResult&) const;
    bool IsZenzEnabled() const;
    void WarmUpZenzAsync() const;

private:
    std::shared_ptr<LexiconRegistry> _lexicons;
    std::shared_ptr<AndroidEngine> _androidEngine;
    std::shared_ptr<AndroidLearning> _learning;
    std::shared_ptr<AndroidExtras> _extras;
    std::filesystem::path _androidRuntime;
    std::shared_ptr<ZenzClient> _zenzClient;
    std::vector<std::int16_t> _connectionMatrix;
    int _connectionDimension = 0;
};
