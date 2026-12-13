#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include "ConversionTypes.h"
// Opt-in inference, explicit conversion only. Never pass input on process command line.
void AndroidAiRerank(const std::filesystem::path& exe,const std::wstring& reading,const std::wstring& context,std::vector<ConversionCandidate>& candidates,const std::wstring& rightContext={},int strength=3);
std::wstring AndroidAiTranslate(const std::filesystem::path& exe,const std::wstring& text);
std::wstring AndroidAiGrammar(const std::filesystem::path& exe,const std::wstring& text);

#ifdef _WIN32
std::wstring AndroidAiPrompt(const std::filesystem::path&,const std::wstring&,const std::wstring&);
#endif
