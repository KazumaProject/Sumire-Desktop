#include "AndroidLearning.h"
#include <cassert>
#include <fstream>
#include <iostream>
int main(){auto p=std::filesystem::temp_directory_path()/"sumire-learning-test-182";std::filesystem::remove_all(p);std::filesystem::create_directories(p);{std::ofstream f(p/"learning.enabled");f<<"high";}AndroidLearning l(p);l.Remember(L"かんじ",L"幹事",true,L"");l.Remember(L"です",L"です",true,L"幹事");ConversionResult r;l.Promote(L"かんじ",L"",r);assert(r.candidates.size()==1&&r.candidates[0].surface==L"幹事");std::vector<LexiconEntry> out;l.LookupPrediction(L"かん",&out);assert(!out.empty()&&out[0].surface==L"幹事");AndroidLearning another(p);another.LookupExact(L"かんじ",&out);assert(out.size()==1);std::filesystem::remove(p/"learning.enabled");another.LookupExact(L"かんじ",&out);assert(out.empty());std::filesystem::remove_all(p);std::cout<<"learning: 4 checks passed\n";}
