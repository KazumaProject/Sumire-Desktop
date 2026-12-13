#include "PersonNameLexicon.h"
#include "AndroidLearning.h"
#include "AndroidNgWords.h"
#include "AndroidSavedOrder.h"
#include <cassert>
#include <fstream>
#include <iostream>
int main(int argc,char** argv){
 assert(argc==2);std::filesystem::path p(argv[1]);
 UserDictionaryLexicon d(p/"android-user-dictionary.tsv");assert(d.IsLoaded());std::vector<LexiconEntry> e;d.LookupExact(L"すみれ",&e);assert(e.size()==1&&e[0].surface==L"菫試験"&&e[0].wordCost==1234&&e[0].leftId==578&&e[0].rightId==578);
 d.LookupPrediction(L"すみ",&e);assert(e.size()==1&&e[0].surface==L"菫試験");
 {std::ofstream f(p/"learning.enabled");f<<"low\n";}AndroidLearning l(p);l.LookupExact(L"すみれ",&e);assert(e.size()==1&&e[0].wordCost==777&&e[0].leftId==1851);l.Remember(L"すみれ",L"菫学習",true,L"");l.LookupExact(L"すみれ",&e);assert(e.size()==1&&e[0].wordCost==777);l.Reject(L"すみれ",L"菫学習",L"");l.LookupExact(L"すみれ",&e);assert(e.size()==1&&e[0].wordCost==777);
 auto ng=LoadAndroidNgRules(p/"ng-words.tsv");assert(IsAndroidNgWord(ng,L"すみれ",L"禁止")&&!IsAndroidNgWord(ng,L"べつ",L"禁止"));auto rules=android_saved_order::load(p/"candidate-order.tsv");assert(rules.size()==1&&rules[0].rank==0&&rules[0].surface==L"菫試験");
 std::ifstream f(p/"learning-v2.tsv");std::string line;std::getline(f,line);assert(line=="#event-seq\t101");std::cout<<"Imported native dictionary, manual score, event sequence, NG rules, saved order: PASS\n";
}
