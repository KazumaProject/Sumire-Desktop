#include "AndroidEngine.h"
#include "AndroidLayer2.h"
#include "AndroidTailPrediction.h"
#include "LexiconRegistry.h"
#include "android-native/session_native.h"
#include <fstream>
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <cstring>
#include <mutex>
#include <atomic>
#include <thread>
#include <chrono>
using namespace converter_native;
namespace {
struct Reader {
    std::ifstream in;
    explicit Reader(const std::filesystem::path& p):in(p,std::ios::binary){if(!in)throw std::runtime_error("asset missing");}
    template<class T> T one(){T x{}; if(!in.read(reinterpret_cast<char*>(&x),sizeof x))throw std::runtime_error("truncated asset");return x;}
    template<class T> std::vector<T> vec(uint64_t n){if(n>30000000)throw std::runtime_error("asset count");auto start=in.tellg();if(start<0)throw std::runtime_error("bad asset offset");in.seekg(0,std::ios::end);auto end=in.tellg();in.seekg(start);if(end<start||static_cast<uint64_t>(end-start)<n*sizeof(T))throw std::runtime_error("truncated array");std::vector<T> a(static_cast<size_t>(n));if(n&&!in.read(reinterpret_cast<char*>(a.data()),static_cast<std::streamsize>(n*sizeof(T))))throw std::runtime_error("truncated array");return a;}
    template<class T,class C> std::vector<T> counted(){return vec<T>(one<C>());}
};
void bits(Reader& r,NativeSuccinctBitVector& b){auto n=r.one<uint64_t>();if(n>100000000)throw std::runtime_error("bad bit length");auto count=r.one<uint64_t>();if(count!=(n+63)/64)throw std::runtime_error("bad bit count");auto w=r.vec<uint64_t>(count);if(w.size()!=(n+63)/64)throw std::runtime_error("bad bit count");if(n%64&&!w.empty()&&(w.back()>>(n%64)))throw std::runtime_error("nonzero padding");std::vector<int32_t> ranks;int sum=0;for(size_t i=0;i<w.size();++i){if(i%4==0)ranks.push_back(sum);sum+=__builtin_popcountll(w[i]);}b.load(w.data(),w.size(),static_cast<int32_t>(n),ranks.data(),ranks.size(),nullptr,0,sum);}
std::vector<uint8_t> bytes(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary|std::ios::ate);if(!f)return {};auto n=f.tellg();if(n<=0||n>100000000)return {};std::vector<uint8_t> b(static_cast<size_t>(n));f.seekg(0);if(!f.read(reinterpret_cast<char*>(b.data()),n))return {};return b;}
std::wstring wide(const std::vector<uint16_t>& a,int start,int end){if(start<0||end<start||static_cast<size_t>(end)>a.size())return {};std::wstring out;for(int i=start;i<end;++i){uint32_t c=a[i];if(c>=0xd800&&c<=0xdbff){if(i+1>=end||a[i+1]<0xdc00||a[i+1]>0xdfff)return {};uint32_t low=a[++i];if(sizeof(wchar_t)==2){out+=static_cast<wchar_t>(c);out+=static_cast<wchar_t>(low);}else out+=static_cast<wchar_t>(0x10000+((c-0xd800)<<10)+(low-0xdc00));}else if(!c||(c>=0xdc00&&c<=0xdfff))return {};else out+=static_cast<wchar_t>(c);}return out;}
bool utf16(const std::wstring& s,std::vector<uint16_t>& out){out.clear();if(s.empty()||s.size()>256)return false;for(size_t i=0;i<s.size();++i){uint32_t c=static_cast<uint32_t>(s[i]);if(!c||c>0x10ffff)return false;if(c>=0xd800&&c<=0xdbff){if(i+1==s.size())return false;uint32_t low=static_cast<uint32_t>(s[++i]);if(low<0xdc00||low>0xdfff)return false;out.push_back(static_cast<uint16_t>(c));out.push_back(static_cast<uint16_t>(low));}else if(c>=0xdc00&&c<=0xdfff)return false;else if(c>0xffff){c-=0x10000;out.push_back(static_cast<uint16_t>(0xd800+(c>>10)));out.push_back(static_cast<uint16_t>(0xdc00+(c&1023)));}else out.push_back(static_cast<uint16_t>(c));}return out.size()<=512;}

void unique(std::vector<std::wstring>& a,const std::wstring& x){if(!x.empty()&&std::find(a.begin(),a.end(),x)==a.end())a.push_back(x);}
}
struct AndroidEngine::Impl {
    NativeSystemDictionary dict; NativeConnectionMatrix conn; NativeLexicalScorer lex; NativeLexicalVocab vocab; NativeNgramRuleSet rules; NativeSystemNgramDictionary ngram; NativeMozcSegmenter seg;
    bool lexReady=false; int dimension=0;
    std::mutex sessionMutex;
    struct Slot {
    std::unique_ptr<NativeConversionSession> cachedSession; std::wstring cachedReading;
    std::vector<std::vector<LexiconEntry>> cachedEntries;
    uint64_t cachedEpoch=0;
    void clearCached(){cachedSession.reset();cachedReading.clear();cachedEntries.clear();}
    } slots[4];
    std::atomic<uint64_t> cacheEpoch{0};
    void clearCached(){for(auto& slot:slots)slot.clearCached();}
};
AndroidEngine::AndroidEngine()=default;
AndroidEngine::~AndroidEngine()=default;
void AndroidEngine::ClearSessionCache() const {
    auto x=std::atomic_load(&impl);if(!x)return;
    x->cacheEpoch.fetch_add(1);
    std::unique_lock<std::mutex> lock(x->sessionMutex,std::try_to_lock);
    if(lock.owns_lock())x->clearCached();
}
bool AndroidEngine::Load(const std::filesystem::path& dir,const std::vector<int16_t>& matrix,int dim,const std::filesystem::path& customNgram){
    try {
        if(dim<=0||dim>32767||matrix.size()!=static_cast<size_t>(dim)*dim)return false;
        auto x=std::make_shared<Impl>(); x->dimension=dim; auto& d=x->dict;
        Reader y(dir/"yomi_termid.louds");bits(y,d.yomi_lbs);bits(y,d.yomi_is_leaf);auto yl=y.counted<uint16_t,uint64_t>();d.yomi_labels.loadRaw(yl.data(),yl.size());auto terms=y.counted<int32_t,uint64_t>();if(d.yomi_lbs.size()!=d.yomi_is_leaf.size()||yl.size()!=static_cast<size_t>(d.yomi_lbs.rank1(d.yomi_lbs.size()))+1||terms.size()!=yl.size()-1)return false;std::vector<int32_t> leaves;for(size_t i=0;i<terms.size();++i){if(terms[i]<-1||terms[i]>=static_cast<int32_t>(terms.size()))return false;if(terms[i]>=0)leaves.push_back(terms[i]+1);}if(leaves.size()!=static_cast<size_t>(d.yomi_is_leaf.rank1(d.yomi_is_leaf.size())))return false;d.yomi_term_ids.loadRaw(leaves.data(),leaves.size());
        Reader t(dir/"tango.louds");bits(t,d.tango_lbs);NativeSuccinctBitVector unused;bits(t,unused);auto tl=t.counted<uint16_t,uint64_t>();if(tl.size()!=static_cast<size_t>(d.tango_lbs.rank1(d.tango_lbs.size()))+1||unused.size()!=d.tango_lbs.size())return false;d.tango_labels.loadRaw(tl.data(),tl.size());
        Reader p(dir/"token_array.bin");auto pos=p.counted<int16_t,uint32_t>();auto cost=p.counted<int16_t,uint32_t>();auto nodes=p.counted<int32_t,uint32_t>();bits(p,d.token_bv);if(pos.size()!=cost.size()||pos.size()!=nodes.size())return false;d.token_pos_indices.copyFrom(pos.data(),pos.size());d.token_word_costs.copyFrom(cost.data(),cost.size());d.token_node_ids.loadRaw(nodes.data(),nodes.size());
        Reader ids(dir/"pos_table.bin");auto l=ids.counted<int16_t,uint32_t>();auto r=ids.vec<int16_t>(l.size());if(dim<=0||l.empty()||std::any_of(l.begin(),l.end(),[&](auto id){return id<0||id>=dim;})||std::any_of(r.begin(),r.end(),[&](auto id){return id<0||id>=dim;})||std::any_of(pos.begin(),pos.end(),[&](auto id){return id<0||static_cast<size_t>(id)>=l.size();})||std::any_of(nodes.begin(),nodes.end(),[&](auto id){return id< -2||id>=d.tango_lbs.size();})||static_cast<size_t>(d.token_bv.rank1(d.token_bv.size()))!=pos.size()||static_cast<size_t>(d.token_bv.size())-pos.size()!=leaves.size()+1)return false;d.token_left_ids.copyFrom(l.data(),l.size());d.token_right_ids.copyFrom(r.data(),r.size());d.finalizeIndex();
        if(dim<=0||matrix.size()!=static_cast<size_t>(dim)*dim||!x->conn.loadDense(matrix.data(),dim))return false;
        auto assets=dir.parent_path()/"android-runtime";for(auto name:{"system_ngram.dat","system_ngram_unigram.dat","system_ngram_standalone_unigram.dat"}){auto b=bytes(assets/"ngram"/name);if(!b.empty())x->ngram.addTable(b.data(),b.size(),std::string(name).find("standalone")!=std::string::npos);}
        x->rules.initDefaultSumireRules();if(!customNgram.empty()&&std::filesystem::exists(customNgram))x->rules.loadCustomRules(customNgram,dim);x->lexReady=x->vocab.loadFromSlxbFile(assets/"lattice"/"lex_bigram_int8.bin",x->lex);
        try {Reader s(assets/"mozc"/"segmenter.dat");if(s.one<uint32_t>()==0x4d47534d&&s.one<uint32_t>()==1){auto ln=s.one<uint32_t>();auto rn=s.one<uint32_t>();(void)rn;auto lc=s.one<uint32_t>();auto rc=s.one<uint32_t>();auto bc=s.one<uint32_t>();auto dc=s.one<uint32_t>();auto ls=s.vec<uint16_t>(lc),rs=s.vec<uint16_t>(rc);auto bs=s.vec<uint8_t>(bc);auto ds=s.vec<uint16_t>(dc);std::vector<int32_t> li(ls.begin(),ls.end()),ri(rs.begin(),rs.end()),di(ds.begin(),ds.end());x->seg.load(ln,li.data(),li.size(),ri.data(),ri.size(),bs.data(),bs.size(),di.data(),di.size());}}catch(const std::exception&){}
        std::atomic_store(&impl,std::move(x));return true;
    }catch(const std::exception&){return false;}
}
ConversionResult AndroidEngine::Convert(const std::wstring& reading,const LexiconRegistry& registry,const std::function<bool()>& cancel,bool layer2,bool tailPrediction,bool reuseSession)const{
    ConversionResult result;auto x=std::atomic_load(&impl);if(!x||reading.empty()||reading.size()>128||(cancel&&cancel())||std::any_of(reading.begin(),reading.end(),[](wchar_t c){auto u=static_cast<uint32_t>(c);return !u||u>0xffff||(u>=0xd800&&u<=0xdfff);}))return result;
    const auto epoch=x->cacheEpoch.load();
    std::vector<uint16_t> input(reading.begin(),reading.end());
    // Include non-system candidates from Desktop's user and optional dictionaries at their original ending positions.
    std::vector<std::vector<LexiconEntry>> endEntries(input.size()+1);for(size_t i=0;i<input.size();++i){if(cancel&&cancel())return {};std::vector<LexiconEntry> entries;registry.LookupExternalPrefix(reading,i,&entries);for(auto& e:entries){if(e.dictionaryKind==DictionaryKind::System||e.reading.empty()||e.reading.size()>input.size()-i||reading.compare(i,e.reading.size(),e.reading)!=0||e.leftId<0||e.rightId<0||e.leftId>=x->dimension||e.rightId>=x->dimension||e.wordCost < -32768||e.wordCost>32767)continue;std::vector<uint16_t> encoded;if(!utf16(e.surface,encoded))continue;auto& bucket=endEntries[i+e.reading.size()];if(bucket.size()<512)bucket.push_back(std::move(e));}}
    auto& slot=x->slots[(layer2?1:0)+(tailPrediction?2:0)];
    std::unique_lock<std::mutex> lock(x->sessionMutex,std::defer_lock);
    const bool ownsCache=reuseSession&&lock.try_lock();
    if(ownsCache&&slot.cachedEpoch!=x->cacheEpoch.load())slot.clearCached();
    const bool cached=ownsCache&&epoch==x->cacheEpoch.load();
    auto makeSession=[&]{auto p=std::make_unique<NativeConversionSession>(&x->dict,&x->conn,x->lexReady?&x->lex:nullptr,x->lexReady?&x->vocab:nullptr,&x->rules);p->setSystemNgram(&x->ngram);if(x->seg.isReady())p->setMozcSegmenter(&x->seg,NativeMozcSegmenter::kModeOnlyEdge);p->setCancelRevision(1);p->setBeamWidth(40);return p;};
    std::unique_ptr<NativeConversionSession> local;size_t prefix=0;
    if(cached){
        if(!slot.cachedSession){slot.clearCached();slot.cachedSession=makeSession();}
        auto same=[](const LexiconEntry& a,const LexiconEntry& b){return a.reading==b.reading&&a.surface==b.surface&&a.wordCost==b.wordCost&&a.leftId==b.leftId&&a.rightId==b.rightId&&a.posId==b.posId&&a.dictionaryKind==b.dictionaryKind&&a.sourceEntryId==b.sourceEntryId;};
        while(prefix<reading.size()&&prefix<slot.cachedReading.size()&&reading[prefix]==slot.cachedReading[prefix]){
            const auto pos=prefix+1;if(pos>=slot.cachedEntries.size())break;
            const auto& a=slot.cachedEntries[pos];const auto& b=endEntries[pos];
            if(a.size()!=b.size()||!std::equal(a.begin(),a.end(),b.begin(),same))break;
            ++prefix;
        }
        if(layer2 && (reading.size()<5 || slot.cachedReading.size()<5 ||
            android_layer2::eligibleInput(reading)!=android_layer2::eligibleInput(slot.cachedReading)))prefix=0;
        try{if(tailPrediction || prefix<slot.cachedReading.size())slot.cachedSession->truncateTo(static_cast<int32_t>(prefix));}catch(...){slot.clearCached();throw;}
        slot.cachedReading.clear();slot.cachedEntries.clear();
    }
    else local=makeSession();
    auto& session=cached?*slot.cachedSession:*local;
    // Failed or cancelled solves must never leave a partially built cached session or a dangling callback.
    struct Guard{NativeConversionSession& session;Impl* owner;uint64_t epoch;bool ok=false;~Guard(){session.setCancelCheck({});if(owner&&(!ok||owner->cacheEpoch.load()!=epoch))owner->clearCached();}} guard{session,cached?x.get():nullptr,epoch};
    session.setCancelCheck(cancel);
    // Reuse Android's native LOUDS search and scaled costs.
    SystemGraphSearchOutput graph;
    std::vector<std::vector<const SystemGraphNodeRecord*>> corrections(input.size()+1);
    if(layer2 && android_layer2::eligibleInput(input)){
        auto packed=android_layer2::pack(input);SystemGraphSearchInput search;
        search.reusable_prefix_len=static_cast<int32_t>(prefix);search.input_utf16=input.data();search.input_len=static_cast<int32_t>(input.size());search.enable_typo=true;search.enable_omission=true;search.cancel_check=&cancel;
        search.typo_cand_offsets=packed.offsets.data();search.typo_cand_ch=packed.chars.data();search.typo_cand_packed=packed.penalties.data();
        x->dict.searchSystemGraph(search,graph);if(graph.cancelled||(cancel&&cancel()))return {};
        auto validSpan=[&](int offset,int len){return offset>=0&&len>0&&len<=512&&static_cast<size_t>(offset)<=graph.utf16_buf.size()&&static_cast<size_t>(len)<=graph.utf16_buf.size()-static_cast<size_t>(offset);};
        for(const auto& n:graph.nodes){if((n.kind!=1&&n.kind!=2)||n.s_pos<0||n.end_index<=n.s_pos||static_cast<size_t>(n.end_index)>input.size()||n.yomi_len!=n.end_index-n.s_pos||n.left_id<0||n.right_id<0||n.left_id>=x->dimension||n.right_id>=x->dimension||!validSpan(n.tango_off,n.tango_len)||!validSpan(n.yomi_off,n.yomi_len))continue;corrections[n.end_index].push_back(&n);}
    }
    for(size_t i=prefix;i<input.size();++i){
        if(cancel&&cancel())return {};session.appendChar(input[i]);auto& es=endEntries[i+1];auto& cs=corrections[i+1];if(es.empty()&&cs.empty())continue;
        std::vector<int32_t> sp,cost,flags,mask,to,tl,yo,yl;std::vector<int16_t> len,l,r;std::vector<uint16_t> t,y;
        auto add=[&](int start,int length,int left,int right,int wordCost,int source,int correction,const uint16_t* surface,int surfaceLen,const uint16_t* yomi,int yomiLen){sp.push_back(start);len.push_back(static_cast<int16_t>(length));l.push_back(static_cast<int16_t>(left));r.push_back(static_cast<int16_t>(right));cost.push_back(wordCost);flags.push_back(source<<8);mask.push_back(correction);to.push_back(static_cast<int32_t>(t.size()));tl.push_back(surfaceLen);t.insert(t.end(),surface,surface+surfaceLen);yo.push_back(static_cast<int32_t>(y.size()));yl.push_back(yomiLen);y.insert(y.end(),yomi,yomi+yomiLen);};
        for(auto& e:es){std::vector<uint16_t> encoded;if(!utf16(e.surface,encoded))continue;add(static_cast<int>(i+1-e.reading.size()),static_cast<int>(e.reading.size()),e.leftId,e.rightId,e.wordCost,e.dictionaryKind==DictionaryKind::Learned?8:e.dictionaryKind==DictionaryKind::User?4:1,0,encoded.data(),static_cast<int>(encoded.size()),input.data()+i+1-e.reading.size(),static_cast<int>(e.reading.size()));}
        for(const auto* n:cs)add(n->s_pos,n->end_index-n->s_pos,n->left_id,n->right_id,n->cost,1,n->kind==1?2:1,graph.utf16_buf.data()+n->tango_off,n->tango_len,graph.utf16_buf.data()+n->yomi_off,n->yomi_len);
        if(!sp.empty())session.injectExternalNodes(static_cast<int32_t>(i+1),static_cast<int32_t>(sp.size()),sp.data(),len.data(),l.data(),r.data(),cost.data(),flags.data(),mask.data(),t.data(),to.data(),tl.data(),y.data(),yo.data(),yl.data());
    }
    if(tailPrediction){
        auto nodes=android_tail::collect(reading,session.nonUnknownTailMask(6),registry,x->dimension,[&](int r,int l){return x->conn.cost(r,l);},cancel);
        if(cancel&&cancel())return {};
        std::vector<int32_t> sp,cost,flags,mask,to,tl,yo,yl;std::vector<int16_t> len,l,r;std::vector<uint16_t> t,y;
        for(const auto& n:nodes){std::vector<uint16_t> st,sy;if(!utf16(n.surface,st)||!utf16(n.reading,sy))continue;sp.push_back(n.start);len.push_back(static_cast<int16_t>(input.size()-n.start));l.push_back(static_cast<int16_t>(n.left));r.push_back(static_cast<int16_t>(n.right));cost.push_back(n.cost);flags.push_back(1<<8);mask.push_back(n.mask);to.push_back(static_cast<int32_t>(t.size()));tl.push_back(static_cast<int32_t>(st.size()));t.insert(t.end(),st.begin(),st.end());yo.push_back(static_cast<int32_t>(y.size()));yl.push_back(static_cast<int32_t>(sy.size()));y.insert(y.end(),sy.begin(),sy.end());}
        if(!sp.empty())session.injectExternalNodes(static_cast<int32_t>(input.size()),static_cast<int32_t>(sp.size()),sp.data(),len.data(),l.data(),r.data(),cost.data(),flags.data(),mask.data(),t.data(),to.data(),tl.data(),y.data(),yo.data(),yl.data(),true);
    }
    SessionSolveRichResult out;session.solveRich(1,1,layer2?64:32,0,true,true,out,tailPrediction?6:0,layer2?16:8);if(out.cancelled||(cancel&&cancel()))return {};
    for(size_t i=0;i<out.costs.size();++i){ConversionCandidate c;c.reading=reading;c.surface=wide(out.surface_u16,out.surface_offsets[i],out.surface_offsets[i+1]);c.totalCost=out.costs[i];c.resolvedReading=wide(out.yomi_u16,out.yomi_offsets[i],out.yomi_offsets[i+1]);c.correctionMask=out.correction_masks[i];c.tailIncomplete=out.tail_incomplete[i]!=0;c.sourceMask=out.source_masks[i];c.systemNgramMatched=out.sys_ngram_matched[i]!=0;c.standaloneUnigram=i<out.standalone_matched.size()&&out.standalone_matched[i]!=0;c.leftId=out.left_ids[i];c.rightId=out.right_ids[i];if(c.surface.empty())continue;int b=out.cand_seg_offsets[i],e=out.cand_seg_offsets[i+1];for(int j=b;j<e;++j){int start=out.seg_spos[j],end=out.seg_epos[j];if(start<0||end<=start||static_cast<size_t>(end)>reading.size()||(j==b?start!=0:start!=out.seg_epos[j-1])){c.bunsetsu.clear();break;}bool split=j==b||std::find(out.split_positions.begin()+out.split_offsets[i],out.split_positions.begin()+out.split_offsets[i+1],start)!=out.split_positions.begin()+out.split_offsets[i+1];if(split){BunsetsuConversion s;s.start=start;c.bunsetsu.push_back(std::move(s));}auto& s=c.bunsetsu.back();s.length=end-s.start;s.reading=reading.substr(s.start,s.length);auto part=wide(out.seg_tango_u16,out.seg_tango_offsets[j],out.seg_tango_offsets[j+1]);s.surface+=part;c.exactSegments.push_back({start,end,std::move(part)});}
        if(c.bunsetsu.empty()||c.bunsetsu.back().start+c.bunsetsu.back().length!=static_cast<int>(reading.size()))continue;for(auto& s:c.bunsetsu){unique(s.alternatives,s.surface);std::vector<LexiconEntry> alternatives;registry.LookupExact(s.reading,&alternatives);for(auto& a:alternatives)unique(s.alternatives,a.surface);unique(s.alternatives,s.reading);}auto duplicate=std::find_if(result.candidates.begin(),result.candidates.end(),[&](const auto& z){return z.surface==c.surface;});
        if(duplicate==result.candidates.end())result.candidates.push_back(std::move(c));
        else if(duplicate->resolvedReading!=c.resolvedReading||duplicate->correctionMask!=c.correctionMask||
                duplicate->totalCost!=c.totalCost||duplicate->sourceMask!=c.sourceMask)
            duplicate->alternatePaths.push_back(std::move(c));
    }
    if(!result.candidates.empty()){const auto& b=result.candidates.front().bunsetsu;for(size_t i=0;i+1<b.size();++i)result.bestBoundaries.push_back(b[i].start+b[i].length);}if(cached&&x->cacheEpoch.load()==epoch){slot.cachedReading=reading;slot.cachedEntries=std::move(endEntries);slot.cachedEpoch=epoch;}guard.ok=true;return result;
}
