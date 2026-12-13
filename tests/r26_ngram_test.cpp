#include "android-native/session_native.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace converter_native;
int main(int argc,char** argv){assert(argc==2);auto p=std::filesystem::path(argv[1]);NativeNgramRuleSet rules;rules.initDefaultSumireRules();
{std::ofstream f(p);f<<"2\t-3000\t732b\t-1\t-1\t304c\t12\t-1\n";}
assert(rules.loadCustomRules(p,2672));uint16_t a[]={0x732b},b[]={0x304c};int32_t wc[]={rules.wordClass(a,1),rules.wordClass(b,1)};int16_t l[]={1,12},r[]={1,2};int32_t flags[]={0,0};assert(wc[0]>0&&wc[1]>0);assert(rules.score(wc,l,r,flags,0,1,-1,-1,-1)==-3000);l[1]=13;assert(rules.score(wc,l,r,flags,0,1,-1,-1,-1)==0);
{std::ofstream f(p);f<<"2\t-7000\t-\t-1\t-1\t-\t-1\t-1\ninvalid\n";}
assert(!rules.loadCustomRules(p,2672));l[1]=12;assert(rules.score(wc,l,r,flags,0,1,-1,-1,-1)==-3000);std::filesystem::remove(p);std::cout<<"custom rule cost, POS matching, atomic malformed rejection: PASS\n";}
