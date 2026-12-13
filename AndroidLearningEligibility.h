#pragma once
// Desktop adaptation of Android LearningEligibilityPolicy.kt (1.7.182).
// Unicode scalar classification avoids locale-dependent wchar_t behavior.
#include <algorithm>
#include <cstdint>
#include <string>
#include <iterator>
namespace android_learning_eligibility {
enum class Mode { Legacy, Strict, Mixed };
struct Range { uint32_t first,last; unsigned kind; };
inline constexpr Range ranges[]={
#include "AndroidLearningUnicode.inc"
};
inline unsigned kind(uint32_t cp){auto it=std::upper_bound(std::begin(ranges),std::end(ranges),cp,[](uint32_t v,const Range& r){return v<r.first;});if(it==std::begin(ranges))return 0;--it;return cp<=it->last?it->kind:0;}
struct Flags{bool letter=false,symbol=false,nonblank=false,valid=true;};
inline Flags classify(const std::wstring& s){Flags f;for(size_t i=0;i<s.size();++i){uint32_t c=static_cast<uint32_t>(s[i]);if(c>=0xd800&&c<=0xdbff){if(i+1==s.size()){f.valid=false;break;}uint32_t low=static_cast<uint32_t>(s[++i]);if(low<0xdc00||low>0xdfff){f.valid=false;break;}c=0x10000+((c-0xd800)<<10)+(low-0xdc00);}else if(!c||c>0x10ffff||(c>=0xdc00&&c<=0xdfff)){f.valid=false;break;}auto k=kind(c);f.letter|=k==1;f.symbol|=k==2;f.nonblank|=k!=3;}return f;}
inline bool eligible(const std::wstring& input,const std::wstring& output,Mode mode){const auto a=classify(input),b=classify(output);if(!a.valid||!b.valid||!a.nonblank||!b.nonblank)return false;return mode==Mode::Legacy||!b.symbol||(mode==Mode::Mixed&&b.letter);}
}
