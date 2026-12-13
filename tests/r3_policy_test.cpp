#include "../AndroidEnglishGrammar.h"
#include "../AndroidNgWords.h"
#include "../AndroidLearning.h"
#include <iostream>
#include <fstream>
#include <cassert>
int main(int argc,char**argv){if(argc!=3)return 1;auto path=std::filesystem::path(argv[1]);auto tmp=std::filesystem::path(argv[2]);std::filesystem::create_directories(tmp);std::filesystem::remove(tmp/"learning-v2.tsv");auto rule=AndroidGrammarSuggest(path,L"I go home yesterday",true);assert(rule&&rule->start==2&&rule->end==4&&rule->replacement==L"went");rule=AndroidGrammarSuggest(path,L"Done!\nWe Walk home yesterday!",true);assert(rule&&rule->replacement==L"Walked");assert(!AndroidGrammarSuggest(path,L"I went home yesterday",true));assert(!AndroidGrammarSuggest(path,L"I remember yesterday",true));assert(!AndroidGrammarSuggest(path,L"He go?",true));assert(!AndroidGrammarSuggest(path,L"He go",false));rule=AndroidGrammarSuggest(path,L"He go",true);assert(rule&&rule->replacement==L"goes");
std::ofstream f(tmp/"ng-words.tsv");f<<"PARTIAL\tbad\nEXACT\treading\tword\n";f.close();auto rules=LoadAndroidNgRules(tmp/"ng-words.tsv");assert(rules.size()==2&&IsAndroidNgWord(rules,L"other",L"badly")&&IsAndroidNgWord(rules,L"reading",L"word")&&!IsAndroidNgWord(rules,L"other",L"word"));
std::ofstream(tmp/"learning.enabled")<<"high";AndroidLearning learning(tmp);learning.Remember(L"にほん",L"日本",true,L"");std::vector<LexiconEntry> entries;learning.LookupExact(L"にほん",&entries);assert(!entries.empty());learning.Reject(L"にほん",L"日本",L"");learning.LookupExact(L"にほん",&entries);assert(entries.size()==1);learning.Reject(L"にほん",L"日本",L"");learning.LookupExact(L"にほん",&entries);assert(entries.empty());std::cout<<"grammar 7, NG 4, rejection 2 checks passed\n";}
