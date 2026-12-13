#include "AndroidEnglishGrammar.h"
#include "BoundedTextFile.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <vector>
#include <regex>
#include <set>
#include <sstream>
#include <cwctype>
namespace {
std::wstring lower(std::wstring s){for(auto& c:s)if(c>=L'A'&&c<=L'Z')c+=32;return s;}
std::wstring upper(std::wstring s){for(auto& c:s)if(c>=L'a'&&c<=L'z')c-=32;return s;}
const std::map<std::wstring,int> subjects={{L"i",0},{L"he",1},{L"she",1},{L"it",1},{L"you",2},{L"we",2},{L"they",2}};
const std::set<std::wstring> clauses={L"and",L"or",L"but",L"that",L"which",L"who",L"when",L"where",L"while",L"after",L"before",L"because",L"if",L"unless",L"although",L"though",L"than",L"what",L"whom",L"whose",L"whether",L"how"};
const std::set<std::wstring> preps={L"about",L"at",L"by",L"during",L"for",L"from",L"in",L"of",L"on",L"over",L"since",L"through",L"to",L"until",L"with"};
const std::set<std::wstring> clauseVerbs={L"believe",L"believes",L"hope",L"hopes",L"know",L"knows",L"recall",L"recalls",L"remember",L"remembers",L"think",L"thinks"};
const std::set<std::wstring> temporalVerbs={L"forget",L"forgets",L"like",L"likes",L"love",L"loves",L"miss",L"misses",L"prefer",L"prefers"};
bool attached(const std::wstring& verb,const std::vector<std::wstring>& tail,size_t cue){size_t i=tail.size()-cue;if(i==0&&(clauseVerbs.count(verb)||temporalVerbs.count(verb)))return false;if(i>1&&clauseVerbs.count(verb))return false;if(i>0&&preps.count(tail[i-1])&&!(i==1&&tail[0]==L"to"&&(verb==L"go"||verb==L"goes")))return false;for(size_t j=0;j<i;j++){auto& w=tail[j];if(clauses.count(w))return false;if(subjects.count(w)&&(j!=i-1||(w!=L"you"&&w!=L"it")))return false;}return true;}
}
std::optional<AndroidGrammarCorrection> AndroidGrammarSuggest(const std::filesystem::path& file,const std::wstring& text,bool starts){
    if(text.empty()||text.size()>4096)return {};
    size_t end=text.size();while(end&&iswspace(text[end-1]))--end;if(!end||text[end-1]==L'?')return {};if(text[end-1]==L'.'||text[end-1]==L'!')--end;
    size_t boundary=end?text.find_last_of(L".!?\n",end-1):std::wstring::npos;if(boundary==std::wstring::npos&&!starts)return {};size_t base=boundary==std::wstring::npos?0:boundary+1;auto sentence=text.substr(base,end-base);
    static const std::wregex simple(L"[ \\t]*[A-Za-z]+(?:[ \\t]+[A-Za-z]+)*[ \\t]*");static const std::wregex word(L"[A-Za-z]+");if(!std::regex_match(sentence,simple))return {};
    std::vector<std::wsmatch> words;for(std::wsregex_iterator it(sentence.begin(),sentence.end(),word),last;it!=last;++it)words.push_back(*it);if(words.size()<2)return {};auto subject=subjects.find(lower(words[0].str()));if(subject==subjects.end())return {};
    auto original=words[1].str(),source=lower(original);std::vector<std::wstring> tail;for(size_t i=2;i<words.size();++i)tail.push_back(lower(words[i].str()));size_t cue=0;if(!tail.empty()&&tail.back()==L"yesterday")cue=1;else if(tail.size()>=2&&tail[tail.size()-2]==L"last"&&(tail.back()==L"week"||tail.back()==L"night"))cue=2;
    int col=subject->second;if(cue&&attached(source,tail,cue))col=col==2?4:3;else if(!tail.empty())return {};
    BoundedTextFile in(file,8*1024*1024);std::string line;auto narrow=std::string(source.begin(),source.end());while(in.Next(line,4096)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.rfind(narrow+"\t",0)!=0)continue;std::istringstream ss(line);std::vector<std::string> f;std::string part;while(std::getline(ss,part,'\t'))f.push_back(part);if(f.size()!=6||f[col+1].empty()||f[col+1]=="-"||!std::all_of(f[col+1].begin(),f[col+1].end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c==' '||c=='\'';}))return {};auto val=f[col+1];std::wstring replacement(val.begin(),val.end());if(original==upper(original))replacement=upper(replacement);else if(original.front()>=L'A'&&original.front()<=L'Z'&&original.substr(1)==lower(original.substr(1)))replacement[0]=upper(replacement.substr(0,1))[0];else if(original!=source)return {};if(replacement==original)return {};auto start=base+static_cast<size_t>(words[1].position());return AndroidGrammarCorrection{start,start+original.size(),original,replacement};}return {};
}
