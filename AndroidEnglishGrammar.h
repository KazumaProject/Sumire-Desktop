#pragma once
#include <filesystem>
#include <string>
#include <optional>
struct AndroidGrammarCorrection {size_t start,end;std::wstring original,replacement;};
std::optional<AndroidGrammarCorrection> AndroidGrammarSuggest(const std::filesystem::path& verbForms,const std::wstring& beforeCursor,bool startsAtDocument);
