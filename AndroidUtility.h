#pragma once
#include <filesystem>
#include <string>
#include <vector>
// Optional JVM bridge for the unchanged Android utility parser. Only invoked on explicit conversion.
std::vector<std::wstring> AndroidUtilityCandidates(const std::filesystem::path& jar, const std::wstring& text);
