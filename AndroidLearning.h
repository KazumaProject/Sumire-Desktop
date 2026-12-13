#pragma once
#include "ILexicon.h"
#include <filesystem>
#include <mutex>
#include <map>
#include <ctime>
#include <chrono>
// Local, explicitly opted-in candidate learning. Never records uncommitted keystrokes.
class AndroidLearning final : public ILexicon {
public:
    explicit AndroidLearning(std::filesystem::path directory);
    DictionaryKind GetKind() const override {return DictionaryKind::Learned;}
    void LookupPrefix(const std::wstring&,size_t,std::vector<LexiconEntry>*) const override;
    void LookupExact(const std::wstring&,std::vector<LexiconEntry>*) const override;
    void LookupPrediction(const std::wstring&,std::vector<LexiconEntry>*) const override;
    int SelectedStrength() const {return Strength();}
    bool Enabled() const {return Strength()!=0;}
    void Remember(const std::wstring& reading,const std::wstring& surface,bool explicitChoice,const std::wstring& leftContext,int baseCost=4500,bool phrase=false,int leftId=-1,int rightId=-1,const std::vector<LearningSegment>& segments={});
    void ResetContext();
    void ObserveEdit(const std::wstring& context);
    bool TrackingCommit() const;
    std::vector<std::wstring> ZeroQuery(const std::wstring& context) const;
    void Reject(const std::wstring& reading,const std::wstring& skipped,const std::wstring& context);
    void RerankContext(const std::wstring& reading,const std::wstring& context,std::vector<ConversionCandidate>& candidates,bool preserve) const;
    void Promote(const std::wstring& reading,const std::wstring& leftContext,ConversionResult&) const;
private:
    struct Entry {std::wstring reading,surface,previous;int usage=0,explicitCount=0,baseScore=4500,penalty=0;bool phrase=false;bool manual=false;int manualScore=0;int leftId=-1,rightId=-1;long long time=0,seq=0;size_t ordinal=0;int pairId=0, millis=0;};
    int Strength() const;
    bool Load(bool force=false) const;
    void Save() const;
    void Prune(bool bigram, long long timestamp);
    mutable unsigned wordWrites_=0, pairWrites_=0;
    mutable size_t lastOrdinal_=0;
    int Cost(const Entry&,int strength) const;
    std::filesystem::path directory_;
    mutable std::mutex mutex_;
    mutable std::map<std::wstring,Entry> entries_;
    mutable long long sequence_=0;
    mutable bool cacheValid_=false;
    mutable bool legacyRows_=false;
    mutable bool loadedConnectionIds_=false;
    mutable std::uintmax_t cachedSize_=0;
    mutable std::filesystem::file_time_type cachedStamp_{};
    mutable std::chrono::steady_clock::time_point cachedAt_{};
    mutable int maxPairId_=0;
    struct Recorded {std::wstring key; bool added;long long seq;};
    std::vector<Recorded> recorded_;
    std::wstring priorReading_,priorOutput_,priorContext_;
    bool fullyDeleted_=false;
    std::wstring lastCommitted_;
    std::chrono::steady_clock::time_point committedAt_{};
    std::vector<const Entry*> RecentPairs(const std::wstring& context) const;
};
