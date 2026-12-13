#include "AndroidLearningEligibility.h"
#include "AndroidLearning.h"
#include <cassert>
#include <fstream>
#include <chrono>
#include <iostream>
using namespace android_learning_eligibility;
int main(){
 assert(eligible(L"れいわはちねん",L"令和8年",Mode::Mixed));assert(!eligible(L"れいわはちねん",L"令和8年",Mode::Strict));assert(!eligible(L"いちにさん",L"123",Mode::Mixed));assert(!eligible(L"かお",L"(^^)",Mode::Mixed));assert(eligible(L"しーぷらすぷらす",L"C++入門",Mode::Mixed));assert(!eligible(L"ねこ",L"\U0001F431",Mode::Mixed));assert(eligible(L"ねこ",L"\U0001F431",Mode::Legacy));assert(eligible(L"ねこ",L"猫\U0001F431",Mode::Mixed));assert(!eligible(L"ねこ",L"　\t",Mode::Legacy));assert(!eligible(L" ",L"猫",Mode::Mixed));assert(!eligible(L"ねこ",std::wstring(1,static_cast<wchar_t>(0xd800)),Mode::Mixed));assert(!eligible(L"いち",L"Ⅰ",Mode::Mixed));
 namespace fs=std::filesystem;auto dir=fs::temp_directory_path()/("sumire-r17-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));fs::create_directories(dir);struct Clean{fs::path p;~Clean(){std::error_code ec;fs::remove_all(p,ec);}} clean{dir};std::ofstream(dir/"learning.enabled")<<"high";AndroidLearning l(dir);std::vector<LexiconEntry> entries;
 l.Remember(L"ねこ",L"\U0001F431",true,L"");l.LookupExact(L"ねこ",&entries);assert(entries.size()==1);std::ofstream(dir/"learning.eligibility")<<"mixed";l.LookupExact(L"ねこ",&entries);assert(entries.empty());
 l.Remember(L"れいわ",L"令和8年",true,L"");l.Remember(L"いち",L"123",true,L"");l.LookupExact(L"れいわ",&entries);assert(entries.size()==1);l.LookupExact(L"いち",&entries);assert(entries.empty());l.Remember(L"こーひー",L"コーヒー",true,L"");AndroidLearning reloaded(dir);reloaded.LookupExact(L"こーひー",&entries);assert(entries.size()==1);
 std::ofstream(dir/"learning.eligibility")<<"strict";reloaded.LookupExact(L"れいわ",&entries);assert(entries.empty());ConversionResult z;reloaded.Promote(L"れいわ",L"",z);assert(z.candidates.empty());reloaded.LookupPrediction(L"れい",&entries);assert(entries.empty());std::ofstream(dir/"learning.eligibility")<<"legacy";reloaded.LookupExact(L"ねこ",&entries);assert(entries.size()==1);reloaded.LookupExact(L"いち",&entries);assert(entries.empty());
 std::cout<<"R17 learning eligibility, Unicode, legacy retention and prolonged sound mark tests passed\n";
}
