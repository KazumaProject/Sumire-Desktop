#include "PersonNameLexicon.h"
#include <cassert>
#include <algorithm>
int main(int argc,char** argv){assert(argc==2);UserDictionaryLexicon lex{std::filesystem::path(argv[1])};assert(lex.IsLoaded());std::vector<LexiconEntry> e;lex.LookupExact(L"ねこ",&e);assert(e.size()==4);assert(std::any_of(e.begin(),e.end(),[](const auto& a){return a.surface==L"猫"&&a.leftId==12&&a.rightId==29&&a.wordCost==1000;}));assert(std::any_of(e.begin(),e.end(),[](const auto& a){return a.surface==L"ぬこ"&&a.wordCost==1300;}));lex.LookupExact(L"#",&e);assert(e.size()==1&&e[0].surface==L"＃"&&e[0].wordCost==500);lex.LookupExact(L"すみれ",&e);assert(e.size()==1&&e[0].surface==L"菫🌸"&&e[0].wordCost==-10);}
