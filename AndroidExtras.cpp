#include "AndroidExtras.h"
#include "MozcSystemLexicon.h"
#include "android-native/kana_typo_neon.h"
#include "AndroidTypoDecoder.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <locale>
#include <codecvt>
#include <stdexcept>
#include <cwctype>
#include <cstdint>
#include <iterator>
namespace {
void unique(std::vector<std::wstring>& a,const std::wstring& s){if(!s.empty()&&std::find(a.begin(),a.end(),s)==a.end())a.push_back(s);}
std::vector<uint8_t> read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary|std::ios::ate);if(!f)return {};auto n=f.tellg();if(n<0||n>64000000)return {};std::vector<uint8_t> b(static_cast<size_t>(n));f.seekg(0);if(!b.empty()&&!f.read(reinterpret_cast<char*>(b.data()),n))return {};return b;}
uint32_t le32(const std::vector<uint8_t>& b,size_t p){if(p+4>b.size())throw std::runtime_error("truncated zero-query data");return uint32_t(b[p])|(uint32_t(b[p+1])<<8)|(uint32_t(b[p+2])<<16)|(uint32_t(b[p+3])<<24);}
std::wstring utf8(const std::string& s){return std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>>().from_bytes(s);}
using Dict=std::unordered_map<std::wstring,std::vector<std::wstring>>;
Dict loadZero(const std::filesystem::path& dir,const std::string& prefix){Dict d;try{auto strings=read(dir/(prefix+"_string.data"));auto tokens=read(dir/(prefix+"_token.data"));if(strings.size()<4||tokens.size()%16)return {};auto n=le32(strings,0);if(n>(strings.size()-4)/8)return {};std::vector<std::wstring> s;for(size_t i=0;i<n;++i){auto p=le32(strings,4+i*8),len=le32(strings,8+i*8);if(p<4+8*n||p>=strings.size()||len>=strings.size()-p||strings[p+len])return {};s.push_back(utf8(std::string(reinterpret_cast<const char*>(strings.data()+p),len)));}for(size_t i=0;i<tokens.size();i+=16){auto k=le32(tokens,i),v=le32(tokens,i+4);if(k>=s.size()||v>=s.size())return {};unique(d[s[k]],s[v]);}}catch(const std::exception&){return {};}return d;}
void lookup(const Dict& d,const std::wstring& k,std::vector<std::wstring>& out){auto i=d.find(k);if(i!=d.end())for(auto& s:i->second)unique(out,s);}
std::wstring lower(std::wstring s){for(auto& c:s)if(c>=L'A'&&c<=L'Z')c+=32;return s;}
std::wstring casing(std::wstring s,const std::wstring& input){bool allUpper=std::all_of(input.begin(),input.end(),[](wchar_t c){return !(c>=L'a'&&c<=L'z');})&&std::any_of(input.begin(),input.end(),[](wchar_t c){return c>=L'A'&&c<=L'Z';});if(allUpper){for(auto& c:s)if(c>=L'a'&&c<=L'z')c-=32;}else if(!input.empty()&&input[0]>=L'A'&&input[0]<=L'Z'&&!s.empty()&&s[0]>=L'a'&&s[0]<=L'z')s[0]-=32;return s;}
}
struct AndroidExtras::Impl {
    std::filesystem::path root;
    mutable std::mutex lock;
    std::vector<std::shared_ptr<MozcSystemLexicon>> aux;
    mutable std::shared_ptr<MozcSystemLexicon> english;
    mutable bool englishTried=false;
    mutable kana_typo::KanaTypoV4Engine typo;
    mutable bool typoTried=false;
    Dict zero,number;
};
AndroidExtras::AndroidExtras(const std::filesystem::path& root):impl_(std::make_shared<Impl>()){
    impl_->root=root;
    for(auto name:{"reading_correction","single_kanji","english_reading","emoji","emoticon","kotowaza","symbol"})try{auto lex=std::make_shared<MozcSystemLexicon>(root/"android-aux"/name,DictionaryKind::Auxiliary);if(lex->IsLoaded())impl_->aux.push_back(std::move(lex));}catch(const std::exception&){}
    auto z=root/"android-runtime"/"mozc"/"zero_query";impl_->zero=loadZero(z,"zero_query");impl_->number=loadZero(z,"zero_query_number");
}
AndroidExtras::~AndroidExtras()=default;
std::vector<std::wstring> AndroidExtras::Auxiliary(const std::wstring& input) const {std::vector<std::wstring> out;if(input.empty()||input.size()>128)return out;for(auto& lex:impl_->aux){std::vector<LexiconEntry> e;lex->LookupExact(input,&e);std::sort(e.begin(),e.end(),[](const auto&a,const auto&b){return a.wordCost<b.wordCost;});size_t n=0;for(auto& x:e){if(n++>=32)break;unique(out,x.surface);}}return out;}
std::vector<std::wstring> AndroidExtras::English(const std::wstring& input) const {std::vector<std::wstring> out;if(input.empty()||input.size()>64||!std::all_of(input.begin(),input.end(),[](wchar_t c){return (c>=L'A'&&c<=L'Z')||(c>=L'a'&&c<=L'z')||c==L'\''||c==L'-'||c==L' ';}))return out;std::lock_guard<std::mutex> l(impl_->lock);if(!impl_->englishTried){impl_->englishTried=true;try{auto p=std::make_shared<MozcSystemLexicon>(impl_->root/"android-english",DictionaryKind::Auxiliary);if(p->IsLoaded())impl_->english=std::move(p);}catch(const std::exception&){}}if(!impl_->english)return out;auto key=lower(input);std::vector<LexiconEntry> e,p;impl_->english->LookupExact(key,&e);impl_->english->LookupPrediction(key,&p);e.insert(e.end(),p.begin(),p.end());std::sort(e.begin(),e.end(),[&](auto&a,auto&b){return a.wordCost+180*static_cast<int>(a.reading.size()-key.size())<b.wordCost+180*static_cast<int>(b.reading.size()-key.size());});for(auto& x:e){unique(out,casing(x.surface,input));if(out.size()>=24)break;}return out;}
std::vector<std::wstring> AndroidExtras::ZeroQuery(const std::wstring& context) const {std::vector<std::wstring> out;size_t end=context.find_last_not_of(L" \t\r\n");if(end==std::wstring::npos)return out;auto c=context.substr(end+1>48?end+1-48:0,std::min<size_t>(48,end+1));for(size_t n=std::min<size_t>(48,c.size());n>0;--n){auto k=c.substr(c.size()-n);lookup(impl_->zero,k,out);if(!out.empty())break;}std::wstring digits;for(auto it=c.rbegin();it!=c.rend();++it){auto ch=*it;if(ch>=L'0'&&ch<=L'9')digits.push_back(ch);else if(ch>=0xff10&&ch<=0xff19)digits.push_back(static_cast<wchar_t>(L'0'+ch-0xff10));else break;}std::reverse(digits.begin(),digits.end());if(!digits.empty()){lookup(impl_->number,digits,out);lookup(impl_->number,L"default",out);}if(out.size()>24)out.resize(24);return out;}
std::vector<android_typo::Reading> AndroidExtras::CorrectionDetails(const std::wstring& input) const {
    std::vector<android_typo::Reading> out;if(input.size()<2||input.size()>64||!std::all_of(input.begin(),input.end(),[](wchar_t c){return (c>=0x3041&&c<=0x3096)||c==0x30fc;}))return out;
    std::lock_guard<std::mutex> l(impl_->lock);if(!impl_->typoTried){impl_->typoTried=true;auto model=read(impl_->root/"android-runtime"/"kana_typo_flick_v4"/"model_v4_int8.bin");if(!model.empty())impl_->typo.loadFromMemory(model.data(),model.size());}if(!impl_->typo.isLoaded())return out;
    // One initial decode plus at most one primary-only refinement, as in Android's
    // bounded multi-pass design. Keep the initial candidate and exploratory branches.
    auto decode = [&](const std::wstring& input,bool branching) {
    std::vector<android_typo::Reading> out;
    if(input.size()<2||input.size()>64)return out;
    std::vector<int32_t> ids{2};for(wchar_t c:input){int id=1;for(size_t j=3;j<std::size(kTypoChars);++j)if(kTypoChars[j][0]==c&&kTypoChars[j][1]==0){id=static_cast<int>(j);break;}ids.push_back(id);}std::vector<float> logits;if(!impl_->typo.infer(ids.data(),static_cast<uint32_t>(ids.size()),logits))return out;const size_t tags=std::size(kTypoTags);if(logits.size()!=ids.size()*tags)return out;
    return android_typo::decodeV4(input,logits,branching);
    };
    out=decode(input,true);
    if(!out.empty()&&out.size()<5){auto next=decode(out.front().text,false);if(!next.empty()&&next.front().text!=input&&std::none_of(out.begin(),out.end(),[&](const auto& x){return x.text==next.front().text;})){auto r=next.front();const auto& f=out.front();r.confidence=std::min(r.confidence,f.confidence);r.maxKeep=std::max(r.maxKeep,f.maxKeep);r.branch=true;r.twoAxis|=f.twoAxis;r.soft|=f.soft;r.leading|=f.leading;r.trailing|=f.trailing;r.swap|=f.swap;r.deletion|=f.deletion;r.edits+=f.edits;out.push_back(std::move(r));}}
    return out;
}
std::vector<std::wstring> AndroidExtras::CorrectReadings(const std::wstring& input) const {std::vector<std::wstring> out;for(const auto& r:CorrectionDetails(input))out.push_back(r.text);return out;}
