#pragma once
#include <filesystem>
#include <string>
#include <vector>
struct AndroidNgRule { bool exact; std::wstring reading,surface; };
std::vector<AndroidNgRule> LoadAndroidNgRules(const std::filesystem::path& file);
bool IsAndroidNgWord(const std::vector<AndroidNgRule>& rules,const std::wstring& reading,const std::wstring& surface);

#include "ConversionTypes.h"
void FilterAndroidCandidates(const std::vector<AndroidNgRule>&,const std::wstring&,ConversionResult&,bool);
