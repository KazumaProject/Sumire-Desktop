#include "AndroidBigramRank.h"
#include "AndroidLearning.h"
#include "AndroidLearningScore.h"
#include "AndroidLearningEligibility.h"
#include "BoundedTextFile.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <chrono>
#include <thread>
#include <array>
#include <limits>
#include <tuple>
#include <set>
#include <string_view>
#include <cstdint>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#endif
namespace {
constexpr unsigned PruneInterval = 50;
constexpr size_t WordLimit = 8000, WordTarget = 7000, PairLimit = 6000, PairTarget = 5000;
constexpr size_t MaxStoredEntries = 200000;
long long now(){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
// The file format is UTF-16 hex on Windows and Unix alike.
std::string hex(const std::wstring& s){
    static const char* digits="0123456789abcdef";std::string o;
    auto emit=[&](uint32_t v){for(int i=12;i>=0;i-=4)o+=digits[(v>>i)&15];};
    for(size_t i=0;i<s.size();++i){uint32_t v=static_cast<uint32_t>(s[i]);
        if(v==0||v>0x10ffff)return {};
        if(v>=0xd800&&v<=0xdbff){if(i+1==s.size())return {};uint32_t low=static_cast<uint32_t>(s[++i]);if(low<0xdc00||low>0xdfff)return {};emit(v);emit(low);}
        else if(v>=0xdc00&&v<=0xdfff)return {};
        else if(v>0xffff){v-=0x10000;emit(0xd800+(v>>10));emit(0xdc00+(v&1023));}
        else emit(v);
    }return o;
}
std::wstring unhex(const std::string& s){
    if(s.empty()||s.size()%4||s.size()>2048)return {};
    std::wstring o;uint32_t high=0;
    for(size_t i=0;i<s.size();i+=4){uint32_t v=0;for(size_t j=i;j<i+4;++j){auto c=s[j];int d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;if(d<0)return {};v=v*16+d;}
        if(high){if(v<0xdc00||v>0xdfff)return {};if(sizeof(wchar_t)==2){o+=static_cast<wchar_t>(high);o+=static_cast<wchar_t>(v);}else o+=static_cast<wchar_t>(0x10000+((high-0xd800)<<10)+(v-0xdc00));high=0;}
        else if(v>=0xd800&&v<=0xdbff)high=v;
        else if(v==0||(v>=0xdc00&&v<=0xdfff))return {};
        else o+=static_cast<wchar_t>(v);
    }return high?std::wstring():o;
}
bool validReading(const std::wstring& s){return !s.empty()&&s.size()<=128&&std::all_of(s.begin(),s.end(),[](wchar_t c){return (c>=0x3041&&c<=0x309f)||c==0x30fc;});}
android_learning_eligibility::Mode eligibilityMode(const std::filesystem::path& dir){
    using M=android_learning_eligibility::Mode;const auto path=dir/"learning.eligibility";std::error_code ec;if(!std::filesystem::exists(path,ec)&&!ec)return M::Legacy;
    BoundedTextFile in(path,64);std::string s;if(!in.Next(s,32))return M::Strict;if(!s.empty()&&s.back()=='\r')s.pop_back();return s=="legacy"?M::Legacy:s=="mixed"?M::Mixed:M::Strict;
}
bool starts(const std::wstring& a,const std::wstring& b){return a.size()>=b.size()&&a.compare(0,b.size(),b)==0;}
bool ends(const std::wstring& a,const std::wstring& b){return !b.empty()&&a.size()>=b.size()&&a.compare(a.size()-b.size(),b.size(),b)==0;}
std::wstring key(const std::wstring& a,const std::wstring& b,const std::wstring& c){return a+L'\0'+b+L'\0'+c;}
struct FileGuard {
    bool ok=false;
#ifdef _WIN32
    HANDLE handle=INVALID_HANDLE_VALUE;
    explicit FileGuard(const std::filesystem::path& p){
        const auto path=p/"learning-v2.lock";const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(40);
        do {handle=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(handle!=INVALID_HANDLE_VALUE){ok=true;return;}if(GetLastError()!=ERROR_SHARING_VIOLATION)return;std::this_thread::sleep_for(std::chrono::milliseconds(2));}while(std::chrono::steady_clock::now()<until);
    }
    ~FileGuard(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
#else
    int fd=-1;
    explicit FileGuard(const std::filesystem::path& p){fd=open((p/"learning-v2.lock").c_str(),O_CREAT|O_RDWR|O_CLOEXEC,0600);if(fd<0)return;const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(40);do{if(flock(fd,LOCK_EX|LOCK_NB)==0){ok=true;return;}if(errno!=EWOULDBLOCK&&errno!=EAGAIN&&errno!=EINTR)return;std::this_thread::sleep_for(std::chrono::milliseconds(2));}while(std::chrono::steady_clock::now()<until);}
    ~FileGuard(){if(fd>=0)close(fd);}
#endif
    FileGuard(const FileGuard&)=delete;FileGuard& operator=(const FileGuard&)=delete;
};
}
AndroidLearning::AndroidLearning(std::filesystem::path dir):directory_(std::move(dir)){}
int AndroidLearning::Strength() const {BoundedTextFile in(directory_/"learning.enabled",64);std::string s;if(!in.Next(s,32))return 0;if(!s.empty()&&s.back()=='\r')s.pop_back();return s=="high"?3:s=="medium"?2:s=="low"?1:0;}
bool AndroidLearning::Load(bool force) const {
    const auto path=directory_/"learning-v2.tsv";
    std::error_code ec;const auto size=std::filesystem::file_size(path,ec);
    if(ec){cacheValid_=false;entries_.clear();sequence_=0;wordWrites_=pairWrites_=0;lastOrdinal_=0;maxPairId_=0;legacyRows_=false;loadedConnectionIds_=false;ec.clear();return !std::filesystem::exists(path,ec)&&!ec;}
    const auto stamp=std::filesystem::last_write_time(path,ec);
    const bool stampOk=!ec;
    const auto checked=std::chrono::steady_clock::now();
    if(!force&&stampOk&&cacheValid_&&size==cachedSize_&&stamp==cachedStamp_&&checked-cachedAt_<std::chrono::milliseconds(250))return true;
    cacheValid_=false;entries_.clear();sequence_=0;wordWrites_=pairWrites_=0;lastOrdinal_=0;maxPairId_=0;legacyRows_=false;loadedConnectionIds_=false;
    if(size>64ULL*1024*1024)return false;
    std::ifstream in(path,std::ios::binary);if(!in)return false;
    std::array<char,8192> buffer{};const auto latest=now()+86400;size_t rows=0;
    while(in.peek()!=std::char_traits<char>::eof()){
        if(++rows>MaxStoredEntries+2)return false;
        bool oversized=false;
        size_t length=0;
        for(;;){
            in.getline(buffer.data(),buffer.size());
            if(in.bad())return false;
            const auto count=in.gcount();
            if(count==0)break;
            length=static_cast<size_t>(count)-(in.fail()||in.eof()?0:1);
            if(std::find(buffer.begin(),buffer.begin()+length,'\0')!=buffer.begin()+length)return false;
            if(!in.fail()||in.eof())break;
            oversized=true;
            in.clear();
        }
        if(oversized||!length)continue;
        std::istringstream ss(std::string(buffer.data(),length));
        std::string a,b,c,extra;Entry e;
        if (ss>>a && a=="#event-seq") {long long seq=0;if((ss>>seq)&&seq>=0&&seq<=1000000000000LL&&!(ss>>extra))sequence_=std::max(sequence_,seq);continue;}
        if (a=="#prune-writes") {
            unsigned words=0,pairs=0;
            if (!(ss>>words>>pairs) || words>=PruneInterval || pairs>=PruneInterval || ss>>extra) return false;
            wordWrites_=words;
            pairWrites_=pairs;
            continue;
        }
        ss.clear();ss.seekg(0);
        if(!(ss>>a>>b>>c>>e.usage>>e.explicitCount>>e.time>>e.seq))continue;
        // R9 rows have seven fields. R13 rows add base score, rejection count, phrase flag.
        ss>>std::ws;if(!ss.eof()){int phrase=0;if(!(ss>>e.baseScore>>e.penalty>>phrase)||e.baseScore<2500||e.baseScore>7500||e.penalty<0||e.penalty>5||(phrase!=0&&phrase!=1))continue;e.phrase=phrase!=0;ss>>std::ws;if(!ss.eof()){if(!(ss>>e.leftId>>e.rightId)||e.leftId>=2672||e.rightId>=2672||e.leftId< -1||e.rightId< -1||(e.leftId<0)!=(e.rightId<0))continue;ss>>std::ws;if(!ss.eof()){int manual=0;if(!(ss>>manual>>e.manualScore)||(manual!=0&&manual!=1)||e.manualScore<0||e.manualScore>32767)continue;e.manual=manual!=0;
            ss>>std::ws;
            if(!ss.eof()){
                if(c=="-"||!(ss>>e.pairId>>e.millis)||e.pairId<0||e.millis<0||e.millis>999||ss>>extra)return false;
                maxPairId_=std::max(maxPairId_,e.pairId);
            }}}}else{legacyRows_=true;e.phrase=false;}
        e.reading=unhex(a);e.surface=unhex(b);if(c!="-")e.previous=unhex(c);
        if((c=="-"?!validReading(e.reading):(a!="-"&&e.reading.empty()))||e.surface.empty()||e.surface.size()>256||(c!="-"&&(e.previous.empty()||e.previous.size()>256))||e.usage<1||(c=="-"&&e.usage>1000000)||e.explicitCount<0||e.explicitCount>e.usage||e.time<0||e.time>latest||e.seq<0||e.seq>1000000000000LL)continue;
        loadedConnectionIds_|=e.leftId>=0;sequence_=std::max(sequence_,e.seq);auto k=key(e.reading,e.surface,e.previous);e.ordinal=++lastOrdinal_;entries_[std::move(k)]=std::move(e);if(entries_.size()>MaxStoredEntries)return false;
    }
    if(in.bad())return false;
    if(stampOk){cacheValid_=true;cachedSize_=size;cachedStamp_=stamp;cachedAt_=checked;}
    return true;
}
void AndroidLearning::Save() const {cacheValid_=false;std::error_code ec;std::filesystem::create_directories(directory_,ec);auto tmp=directory_/"learning-v2.tmp";auto dest=directory_/"learning-v2.tsv";if(legacyRows_){auto backup=directory_/"learning-r9-backup.tsv";if(!std::filesystem::exists(backup,ec)){if(ec)return;std::filesystem::copy_file(dest,backup,std::filesystem::copy_options::none,ec);if(ec)return;}}if(!loadedConnectionIds_&&std::any_of(entries_.begin(),entries_.end(),[](const auto& kv){return kv.second.leftId>=0;})){auto backup=directory_/"learning-r17-backup.tsv";ec.clear();if(!std::filesystem::exists(backup,ec)&&!ec&&std::filesystem::exists(dest,ec)&&!ec){std::filesystem::copy_file(dest,backup,std::filesystem::copy_options::none,ec);if(ec)return;}}std::ofstream f(tmp,std::ios::trunc);if(!f)return;f<<"#event-seq\t"<<sequence_<<'\n'; 
    std::vector<const Entry*> ordered;
    ordered.reserve(entries_.size());
    for (const auto& kv : entries_) ordered.push_back(&kv.second);
    std::sort(ordered.begin(), ordered.end(), [](const Entry* x, const Entry* y){return x->ordinal < y->ordinal;});
    for(const auto* stored : ordered){const auto& e=*stored;f<<(e.reading.empty()?"-":hex(e.reading))<<'\t'<<hex(e.surface)<<'\t'<<(e.previous.empty()?"-":hex(e.previous))<<'\t'<<e.usage<<'\t'<<e.explicitCount<<'\t'<<e.time<<'\t'<<e.seq<<'\t'<<e.baseScore<<'\t'<<e.penalty<<'\t'<<e.phrase;if(!e.previous.empty())f<<"\t-1\t-1\t0\t0\t"<<e.pairId<<'\t'<<e.millis;else if(e.manual)f<<'\t'<<e.leftId<<'\t'<<e.rightId<<'\t'<<1<<'\t'<<e.manualScore;else if(e.leftId>=0&&e.rightId>=0)f<<'\t'<<e.leftId<<'\t'<<e.rightId;f<<'\n';}
    f<<"#prune-writes\t"<<wordWrites_<<'\t'<<pairWrites_<<'\n';
    const auto bytes=f.tellp();
    f.close();
    if(!f || bytes<0 || bytes>static_cast<std::streamoff>(64ULL*1024*1024) || entries_.size()>MaxStoredEntries){
        std::filesystem::remove(tmp,ec);
        return;
    }
#ifdef _WIN32
    MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
#else
    std::filesystem::rename(tmp,dest,ec);
#endif
}
int AndroidLearning::Cost(const Entry& e,int s) const {return s&&e.manual?e.manualScore:s?android_learning_score::effective({e.baseScore,e.usage,e.explicitCount,e.penalty,e.phrase,e.time,e.seq},s,now(),sequence_):4500;}
void AndroidLearning::Prune(bool bigram, long long timestamp)
{
    auto& writes = bigram ? pairWrites_ : wordWrites_;
    if (++writes < PruneInterval) return;
    writes = 0;
    const auto limit = bigram ? PairLimit : WordLimit;
    const auto target = bigram ? PairTarget : WordTarget;
    std::vector<decltype(entries_)::iterator> victims;
    size_t total = 0;
    for (auto it = entries_.begin(); it != entries_.end(); ++it)
    {
        const auto& e = it->second;
        if ((!e.previous.empty()) != bigram) continue;
        ++total;
        if (bigram || !e.manual) victims.push_back(it);
    }
    if (total <= limit) return;
    auto dropAll = [&](auto predicate) {
        victims.erase(std::remove_if(victims.begin(), victims.end(), [&](auto it) {
            if (!predicate(it->second)) return false;
            entries_.erase(it);
            --total;
            return true;
        }), victims.end());
    };
    if (!bigram)
    {
        dropAll([](const Entry& e) { return e.penalty >= 2 && e.usage <= e.penalty; });
        if (total > target)
            dropAll([&](const Entry& e) {
                return e.phrase && e.usage <= 1 && e.time < timestamp - 30LL*86400;
            });
    }
    if (total <= target) return;
    std::sort(victims.begin(), victims.end(), [bigram](auto x, auto y) {
        const Entry& a = x->second;
        const Entry& b = y->second;
        if (bigram)
            return std::tie(a.usage,a.time,a.millis,a.ordinal) < std::tie(b.usage,b.time,b.millis,b.ordinal);
        return std::tie(a.usage,a.explicitCount,a.seq,a.time,a.ordinal) <
               std::tie(b.usage,b.explicitCount,b.seq,b.time,b.ordinal);
    });
    const size_t excess = std::min(total - target, victims.size());
    for (size_t i = 0; i < excess; ++i) entries_.erase(victims[i]);
}

namespace {
std::wstring token(std::wstring value,size_t limit) {
    auto blank=[](wchar_t c){return android_learning_eligibility::kind(c)==3 || (c>=9&&c<=13);};
    while(!value.empty()&&blank(value.back()))value.pop_back();
    while(!value.empty()&&blank(value.front()))value.erase(value.begin());
    while(!value.empty()&&std::wstring_view(L"。、.,！？!?").find(value.back())!=std::wstring_view::npos)value.pop_back();
    if(value.empty()||hex(value).size()>limit*4)return {};
    for(auto c:value)if(android_learning_eligibility::kind(c)==1 || (c>=L'0'&&c<=L'9'))return value;
    return {};
}
}

void AndroidLearning::ResetContext(){
    std::lock_guard<std::mutex> l(mutex_);
    lastCommitted_.clear();
    recorded_.clear();
    priorOutput_.clear();
    priorReading_.clear();
    priorContext_.clear();
    fullyDeleted_=false;
}
bool AndroidLearning::TrackingCommit() const {
    std::lock_guard<std::mutex> l(mutex_);
    return !recorded_.empty() && std::chrono::steady_clock::now()-committedAt_<=std::chrono::seconds(10);
}
void AndroidLearning::ObserveEdit(const std::wstring& context){
    std::lock_guard<std::mutex> l(mutex_);
    if(recorded_.empty())return;
    if(std::chrono::steady_clock::now()-committedAt_>std::chrono::seconds(10)){recorded_.clear();return;}
    fullyDeleted_=context==priorContext_ || ends(context,priorContext_);
    if(fullyDeleted_)lastCommitted_.clear();
}

void AndroidLearning::Remember(const std::wstring& reading, const std::wstring& surface, bool explicitChoice,
    const std::wstring& context, int baseCost, bool phrase, int leftId, int rightId,
    const std::vector<LearningSegment>& segments)
{
    std::lock_guard<std::mutex> l(mutex_);
    const auto strength=Strength();
    const auto clock=std::chrono::steady_clock::now();
    const auto previous=clock-committedAt_<=std::chrono::seconds(30) && ends(context,lastCommitted_)
        ? token(lastCommitted_,16):std::wstring{};
    const auto undo=std::move(recorded_);
    recorded_.clear();
    const bool rollback=fullyDeleted_&&clock-committedAt_<=std::chrono::seconds(10)&&
        (context==priorContext_||ends(context,priorContext_))&&surface!=priorOutput_&&
        (starts(reading,priorReading_)||starts(priorReading_,reading));
    fullyDeleted_=false;
    lastCommitted_.clear();
    if(!strength || !validReading(reading) || surface.empty() || surface.size()>256 || hex(surface).empty())return;
    FileGuard fg(directory_);
    if(!fg.ok || !Strength() || !Load(true))return;
    const auto mode=eligibilityMode(directory_);
    auto parts=segments;
    std::wstring raw,display;
    for(auto& part:parts){raw+=part.reading;display+=part.surface;}
    if(parts.size()<2 || reading!=raw || surface!=display)
        parts={{reading,surface,baseCost,leftId,rightId,explicitChoice}};
    const bool high=strength==3;
    auto identity=[&](const LearningSegment& part){
        return !part.selected && part.reading==part.surface &&
            (part.reading.size()==1 || (!high && std::all_of(part.reading.begin(),part.reading.end(),
                 [](wchar_t c){return c>=0x3041 && c<=0x309f;})));
    };
    const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const auto timestamp=ms/1000;
    std::vector<LearningSegment> words;
    int sum=0;
    bool selected=false;
    for(auto& part:parts){
        if(!validReading(part.reading)||part.surface.empty()||hex(part.surface).empty())return;
        part.selected|=explicitChoice;
        selected|=part.selected;
        sum+=android_learning_score::base(part.cost);
        if(!identity(part) && android_learning_eligibility::eligible(part.reading,part.surface,mode))words.push_back(part);
    }
    if(parts.size()>1 && parts.size()<=(high?4:3) && reading.size()<=(high?20:16) &&
       hex(surface).size()<=(high?24:20)*4 && (high || surface.find_first_of(L"。、！？!?.,")==std::wstring::npos)){
        LearningSegment complete{reading,surface,sum/static_cast<int>(parts.size()),leftId,rightId,selected};
        if(!identity(complete)&&android_learning_eligibility::eligible(reading,surface,mode))words.push_back(complete);
    }
    if(words.empty())return;
    if(rollback)for(const auto& rec:undo){
        auto it=entries_.find(rec.key);
        if(it==entries_.end()||it->second.manual||it->second.seq!=rec.seq)continue;
        auto& e=it->second;
        if(e.reading==reading&&e.surface==surface)continue;
        if(rec.added){entries_.erase(it);continue;}
        e.usage=std::max(1,e.usage-1);
        e.explicitCount=std::max(0,e.explicitCount-1);
        e.penalty=std::min(5,e.penalty+1);
        if(e.penalty>=2&&e.usage<=e.penalty)entries_.erase(it);
    }
    priorContext_=context.size()>32?context.substr(context.size()-32):context;
    priorReading_=reading;
    priorOutput_=surface;
    if(sequence_>=1000000000000LL){for(auto& kv:entries_)kv.second.seq=0;sequence_=0;}
    ++sequence_;
    std::set<std::wstring> seen;
    auto add=[&](const LearningSegment& item,const std::wstring& prev,bool isPhrase){
        auto k=key(item.reading,item.surface,prev);
        if(!seen.insert(k).second)return;
        auto& e=entries_[k];
        if(prev.empty()&&!e.manual)recorded_.push_back({k,!e.usage,sequence_});
        if(!prev.empty()&&!e.pairId&&maxPairId_<2147483647)e.pairId=++maxPairId_;
        if(!e.usage){
            e.ordinal=++lastOrdinal_;
            e.reading=item.reading;
            e.surface=item.surface;
            e.previous=prev;
            e.baseScore=android_learning_score::base(item.cost);
        }
        e.phrase|=isPhrase;
        if(item.left>=0&&item.right>=0&&item.left<2672&&item.right<2672){e.leftId=item.left;e.rightId=item.right;}
        e.penalty=std::max(0,e.penalty-1);
        if(e.usage<(prev.empty()?1000000:2147483647))++e.usage;
        if(item.selected)e.explicitCount=std::min(e.usage,e.explicitCount+1);
        e.time=timestamp;
        e.millis=static_cast<int>(ms%1000);
        e.seq=sequence_;
    };
    for(const auto& item:words)add(item,L"",(phrase||parts.size()>1)&&item.reading==reading);
    Prune(false,timestamp);
    const auto before=seen.size();
    auto pair=[&](const std::wstring& prev,const std::wstring& input,const std::wstring& output){
        auto next=token(output,24);
        if(!prev.empty()&&!next.empty()&&android_learning_eligibility::eligible(input,output,mode))
            add({input.substr(0,24),next},prev,false);
    };
    pair(previous,parts.front().reading,parts.front().surface);
    if(parts.size()>1)pair(previous,reading,surface);
    for(size_t i=1;i<parts.size();++i)pair(token(parts[i-1].surface,16),parts[i].reading,parts[i].surface);
    if(seen.size()>before)Prune(true,timestamp);
    lastCommitted_=parts.back().surface;
    committedAt_=clock;
    Save();
}

std::vector<const AndroidLearning::Entry*> AndroidLearning::RecentPairs(const std::wstring& context) const {
    std::vector<const Entry*> recent;
    if(!ends(context,lastCommitted_) || std::chrono::steady_clock::now()-committedAt_>std::chrono::seconds(30))return recent;
    const auto prev=token(lastCommitted_,16);
    if(prev.empty())return recent;
    for(const auto& kv:entries_)if(kv.second.previous==prev)recent.push_back(&kv.second);
    std::stable_sort(recent.begin(),recent.end(),[](auto x,auto y){
        if(x->time!=y->time)return x->time>y->time;
        return x->millis!=y->millis?x->millis>y->millis:x->ordinal<y->ordinal;
    });
    if(recent.size()>32)recent.resize(32);
    return recent;
}

std::vector<std::wstring> AndroidLearning::ZeroQuery(const std::wstring& context) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const int s=Strength();
    if(!s||context.empty())return {};
    FileGuard fg(directory_);
    if(!fg.ok||!Load())return {};
    auto entries=RecentPairs(context);
    const auto t=now();
    auto weight=[&](const Entry* e){
        double days=e->time>0?std::max(0LL,t-e->time)/86400.:0.;
        return e->usage*std::pow(.5,days/(s==3?21.:s==2?14.:7.));
    };
    std::stable_sort(entries.begin(),entries.end(),[&](auto x,auto y){return weight(x)>weight(y);});
    std::vector<std::wstring> results;
    auto mode=eligibilityMode(directory_);
    for(auto e:entries){
        if(e->usage<(s==1?3:2) && !(s==3&&e->time>0&&t>=e->time&&t-e->time<=604800))continue;
        if(!android_learning_eligibility::eligible(e->reading,e->surface,mode))continue;
        if(std::find(results.begin(),results.end(),e->surface)==results.end())results.push_back(e->surface);
        if(results.size()>=6)break;
    }
    return results;
}
void AndroidLearning::LookupPrefix(const std::wstring& input,size_t start,std::vector<LexiconEntry>* out) const {if(!out)return;out->clear();if(start>=input.size())return;std::lock_guard<std::mutex> l(mutex_);int s=Strength();if(!s)return;FileGuard fg(directory_);if(!fg.ok)return;if(!Load())return;const auto mode=eligibilityMode(directory_);for(auto& kv:entries_){auto& e=kv.second;if(!e.previous.empty()||e.reading.size()>input.size()-start||input.compare(start,e.reading.size(),e.reading)!=0||!android_learning_eligibility::eligible(e.reading,e.surface,mode))continue;LexiconEntry v;v.reading=e.reading;v.surface=e.surface;v.wordCost=Cost(e,s);v.dictionaryKind=DictionaryKind::Learned;v.leftId=std::max(0,e.leftId);v.rightId=std::max(0,e.rightId);out->push_back(std::move(v));}}
void AndroidLearning::LookupExact(const std::wstring& input,std::vector<LexiconEntry>* out) const {LookupPrefix(input,0,out);if(out)out->erase(std::remove_if(out->begin(),out->end(),[&](const auto&e){return e.reading!=input;}),out->end());}
void AndroidLearning::LookupPrediction(const std::wstring& input,std::vector<LexiconEntry>* out) const {if(!out)return;out->clear();if(input.empty())return;std::lock_guard<std::mutex> l(mutex_);int s=Strength();if(!s)return;FileGuard fg(directory_);if(!fg.ok)return;if(!Load())return;const auto mode=eligibilityMode(directory_);for(auto& kv:entries_){auto& e=kv.second;if(!e.previous.empty()||e.reading.size()<=input.size()||!starts(e.reading,input)||!android_learning_eligibility::eligible(e.reading,e.surface,mode))continue;LexiconEntry v;v.reading=e.reading;v.surface=e.surface;v.wordCost=Cost(e,s)+180*static_cast<int>(e.reading.size()-input.size());v.dictionaryKind=DictionaryKind::Learned;v.leftId=std::max(0,e.leftId);v.rightId=std::max(0,e.rightId);out->push_back(std::move(v));}std::sort(out->begin(),out->end(),[](auto&a,auto&b){return a.wordCost<b.wordCost;});if(out->size()>12)out->resize(12);}
void AndroidLearning::Promote(const std::wstring& reading,const std::wstring& context,ConversionResult& result) const {std::lock_guard<std::mutex> l(mutex_);int s=Strength();if(!s)return;FileGuard fg(directory_);if(!fg.ok)return;if(!Load())return;const auto mode=eligibilityMode(directory_);const Entry* best=nullptr;int score=100000;for(auto& kv:entries_){auto& e=kv.second;if(e.reading!=reading||!e.previous.empty()||!android_learning_eligibility::eligible(e.reading,e.surface,mode))continue;bool strong=e.manual||android_learning_score::strong({e.baseScore,e.usage,e.explicitCount,e.penalty,e.phrase,e.time,e.seq},s);if(!strong)continue;int c=Cost(e,s);if(c<score||(best&&c==score&&e.ordinal<best->ordinal)){best=&e;score=c;}}if(!best)return;auto it=std::find_if(result.candidates.begin(),result.candidates.end(),[&](auto& c){return c.surface==best->surface;});if(it!=result.candidates.end()){it->sourceMask|=8;std::rotate(result.candidates.begin(),it,it+1);}else{ConversionCandidate c;c.reading=reading;c.surface=best->surface;c.totalCost=score;c.sourceMask=8;c.resolvedReading=reading;c.leftId=best->leftId;c.rightId=best->rightId;BunsetsuConversion b;b.start=0;b.length=static_cast<int>(reading.size());b.reading=reading;b.surface=best->surface;b.alternatives={best->surface,reading};c.bunsetsu.push_back(std::move(b));result.candidates.insert(result.candidates.begin(),std::move(c));}result.bestBoundaries.clear();auto& bs=result.candidates.front().bunsetsu;for(size_t i=0;i+1<bs.size();++i)result.bestBoundaries.push_back(bs[i].start+bs[i].length);}

void AndroidLearning::Reject(const std::wstring& reading,const std::wstring& skipped,const std::wstring& context){if(reading.empty()||skipped.empty())return;std::lock_guard<std::mutex> lock(mutex_);if(!Strength())return;FileGuard fg(directory_);if(!fg.ok||!Strength())return;if(!Load(true))return;bool changed=false;for(auto it=entries_.begin();it!=entries_.end();){auto& e=it->second;if(!e.manual&&e.reading==reading&&e.surface==skipped&&e.previous.empty()){changed=true;e.usage=std::max(1,e.usage-1);e.explicitCount=std::max(0,std::min(e.usage,e.explicitCount-1));e.penalty=std::min(5,e.penalty+1);if(e.penalty>=2&&e.usage<=e.penalty){it=entries_.erase(it);continue;}}++it;}if(changed)Save();}

void AndroidLearning::RerankContext(const std::wstring& reading,const std::wstring& context,std::vector<ConversionCandidate>& candidates,bool preserve) const {
    if(context.empty())return; std::lock_guard<std::mutex> lock(mutex_); const int strength=Strength();if(!strength)return;FileGuard fg(directory_);if(!fg.ok||!Load())return;const auto mode=eligibilityMode(directory_);std::map<std::wstring,int> bonuses;
    for(auto row:RecentPairs(context)){const auto& e=*row;if(e.reading!=reading||!android_learning_eligibility::eligible(e.reading,e.surface,mode))continue;auto& v=bonuses[e.surface];v=std::max(v,android_bigram::bonus(e.usage,e.time,now(),strength));}
    android_bigram::rerank(reading,candidates,bonuses,preserve);
}
